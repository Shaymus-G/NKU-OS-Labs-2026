#!/usr/bin/env python3
"""Build real Lab7 images in isolated trees. The grader is run separately."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
CASES = ("hello", "sleep", "sleepkill", "forktest", "cow", "stride-priority",
         "edges", "stride-edges", "extra", "stride-extra", "cycle", "recursive",
         "overlap", "foreign")
MODE = {"extra": 1, "cycle": 2, "recursive": 3, "overlap": 4, "foreign": 5}
FAULTS = {
    "cycle": ("blocked pid=2 waits=A owner=1", "wait cycle object=B current=1 owner=2",
              "pid=1 waits=B owner=2", "pid=2 waits=A owner=1"),
    "recursive": ("recursive lock object=A current=1 owner=1",),
    "overlap": ("overlap object=counter current=2 owner=1",),
    "foreign": ("foreign unlock object=A current=2 owner=1",),
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare(tree, job):
    tree.mkdir()
    shutil.copy2(ROOT / "Makefile", tree)
    for name in ("kern", "tools", "user", "libs"):
        shutil.copytree(ROOT / name, tree / name, ignore=shutil.ignore_patterns("__pycache__"))
    if job == "cow":
        shutil.copy2(HERE / "cow.c", tree / "user/lab7cow.c")
    if job == "edges":
        path = tree / "kern/sync/check_sync.c"
        text = path.read_text()
        for old, new in (
            ("void check_sync(void){", '#include "../../tools/lab7_c/phi_cases.inc"\n'
             "void check_sync(void){\n    check_phi_edges();"),
            ("#define TIMES  4", "#define TIMES  32"),
            ("#define SLEEP_TIME 10", "#define SLEEP_TIME 1"),
            ("    monitor_free(&mt, N);", "    balanced();\n    monitor_free(&mt, N);"),
        ):
            require(text.count(old) == 1, "hook changed: " + old)
            text = text.replace(old, new)
        path.write_text(text)


def boot(tree, env, fault, log):
    marker = b"K> " if fault else b"init check memory pass."
    data = bytearray()
    proc = subprocess.Popen(["make", "qemu"], cwd=tree, env=env, start_new_session=True,
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    deadline = time.monotonic() + 45
    try:
        with selectors.DefaultSelector() as sel:
            sel.register(proc.stdout, selectors.EVENT_READ)
            while sel.select(max(0, deadline - time.monotonic())):
                block = os.read(proc.stdout.fileno(), 65536)
                if not block:
                    break
                data.extend(block)
                if marker in data or b"panic" in data.lower() or time.monotonic() >= deadline:
                    break
    finally:
        try:
            tail, _ = proc.communicate(input=b"\x01x", timeout=2)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGTERM)
            tail, _ = proc.communicate(timeout=5)
        data.extend(tail)
        text = data.decode(errors="replace").replace("\r", "").replace("\0", "\\x00")
        log.write_text(text.rstrip() + "\n")
    require(marker in data and "panic" not in text.lower(), "guest failed: " + str(log))
    return text, proc.returncode


def verify(text, job, stride):
    policy = "stride" if stride else "RR"
    require("sched class: " + policy + "_scheduler" in text, "wrong scheduler")
    if job in FAULTS:
        require(all("[sync] " + m in text for m in FAULTS[job]), "wrong fault")
        require("Welcome to the kernel debug monitor!!" in text and "hello pass." not in text,
                "fault did not stop in monitor")
        return "expected diagnostic and K> prompt"
    rounds = 32 if job == "edges" else 4
    for kind in ("sema", "condvar"):
        prefix = "philosopher_" + kind
        for pattern in (r"I am No\.(\d+) " + prefix, r"No\.(\d+) " + prefix + " quit"):
            require(sorted(map(int, re.findall(pattern, text))) == list(range(5)), pattern)
        records = re.findall(r"Iter (\d+), No\.(\d+) " + prefix + r" is (thinking|eating)", text)
        expected = Counter((str(n), str(i), action) for i in range(5)
                           for n in range(1, rounds + 1) for action in ("thinking", "eating"))
        require(Counter(records) == expected, "wrong per-thread progress: " + kind)
    require("all user-mode processes have quit." in text, "cleanup")
    expected = {
        "extra": ["[sync] contention, direct handoff and reuse PASS",
                  "[rcu] two readers retain v1, new reader sees v2 PASS",
                  "[rcu] overlapping readers and serialized writers PASS",
                  "[rcu] 67 objects reclaimed, empty domain and balanced permits PASS", "hello pass."],
        "edges": ["[phi] both blockers, two grants and balanced monitor x5 PASS", "hello pass."],
        "priority": ["main: wait pids over", "stride sched correct result:"],
        "cow": ["COW two-page parent/child isolation x8 PASS"],
    }.get(job, [job + " pass."])
    require(all(s in text for s in expected), "missing markers: " + str(expected))
    return f"sema={5*rounds} condvar={5*rounds} exits=10 memory=ok"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log-dir", required=True, type=Path)
    parser.add_argument("--cases", nargs="+", choices=CASES, default=CASES)
    args = parser.parse_args()
    logs = args.log_dir.resolve()
    logs.mkdir(parents=True, exist_ok=False)
    files = [ROOT / "Makefile"]
    for folder in ("kern", "libs", "user", "tools"):
        files.extend(f for f in (ROOT / folder).rglob("*") if f.is_file()
                     and "__pycache__" not in f.parts)
    manifest = {"commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                                 text=True).strip(),
                "inputs": {str(f.relative_to(ROOT)): sha(f) for f in sorted(files)}, "images": {}}
    with (logs / "environment.log").open("w") as out:
        for name in ("qemu-system-riscv64", "riscv64-unknown-elf-gcc", "python3", "make"):
            subprocess.run([name, "--version"], stdout=out, stderr=subprocess.STDOUT, check=True)
    with (logs / "summary.log").open("w") as summary:
        for case in args.cases:
            stride = case.startswith("stride-")
            job = case.removeprefix("stride-")
            env = os.environ.copy()
            env.pop("DEFS", None)
            flags = ["-DLAB7_SCHED_STRIDE"] if stride else []
            if job in MODE:
                flags.append("-DLAB7_CHALLENGE=" + str(MODE[job]))
            if flags:
                env["DEFS"] = " ".join(flags)
            target = {"cow": "lab7cow", "sleep": "sleep", "sleepkill": "sleepkill",
                      "forktest": "forktest", "priority": "priority"}.get(job)
            with tempfile.TemporaryDirectory(prefix="lab7-c-") as tmp:
                tree = Path(tmp) / "src"
                prepare(tree, job)
                build = ["make", "-j4"] + (["build-" + target] if target else [])
                with (logs / (case + "-build.log")).open("w") as out:
                    print("DEFS=" + env.get("DEFS", ""), *build, file=out, flush=True)
                    for cmd in (["make", "clean"], build):
                        subprocess.run(cmd, cwd=tree, env=env, check=True, stdout=out,
                                       stderr=subprocess.STDOUT, timeout=120)
                manifest["images"][case] = sha(tree / "bin/ucore.img")
                (logs / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
                text, rc = boot(tree, env, job in FAULTS, logs / (case + ".log"))
                result = verify(text, job, stride)
                msg = f"PASS {case} {result} host-stop make-qemu-exit={rc}"
                print(msg, file=summary, flush=True)
                print(msg, flush=True)


if __name__ == "__main__":
    main()
