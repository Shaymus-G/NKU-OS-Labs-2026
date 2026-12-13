#!/usr/bin/env python3
"""B's RR/ABI regressions. Run in Linux/WSL with the course toolchain on PATH.

Only temporary source copies are instrumented. Teacher tests stay unchanged;
the RR portion is extracted for independent checking while Stride is unfinished.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import subprocess
import tempfile
from time import monotonic

ROOT = Path(__file__).resolve().parent.parent
DONE = b"init check memory pass."
CASES = {
    "hello": ("hello pass.",),
    "exit": ("exit pass.",),
    "yield": ("yield pass.",),
    "forktest": ("forktest pass.",),
    "forktree": ("I am ''",),
    "spin": ("kill returns 0", "wait returns 0", "spin may pass."),
    "waitkill": ("kill parent ok.", "kill child1 ok."),
    "pgdir": ("pgdir pass.",),
    "testbss": ("testbss may pass.", "killed by exception"),
    "priority": ("main: wait pids over", "sched result:", "set priority to 5"),
    "b_interfaces": (
        "[Test RR Scheduler] PASS",
        "B RR: order, ownership, remainder, limits and tick boundaries PASS",
        "B user: syscall exec enters a new ELF and exits 42 PASS",
        "B user: syscall holes/range, time/priority, RV64 pointer and exec rejection PASS",
        "B user: CPU-bound workers without yield PASS",
    ),
    "c_lifecycle": (
        "C VM: CLONE_VM visibility and refcount PASS",
        "C VM: real page exhaustion and partial fork rollback PASS",
        "C VM: shared PPNs, denied read-only/absent writes, COW OOM, split and re-use PASS",
        "C VM: free pages restored",
        "C user: fork isolation, cross-page wait output and repeat wait PASS",
        "C user: orphan handoff and invalid kill PASS",
        "C user: adopted running child finished",
    ),
}


def command(args, cwd, log):
    with log.open("w") as f:
        f.write("COMMAND: " + " ".join(map(str, args)) + "\n")
        f.flush()
        result = subprocess.run(args, cwd=cwd, stdout=f, stderr=subprocess.STDOUT,
                                timeout=120)
        f.write("\nEXIT: %d\n" % result.returncode)
    if result.returncode:
        raise RuntimeError("command failed; see " + str(log))


def run_guest(source, log, timeout):
    args = ["qemu-system-riscv64", "-machine", "virt", "-nographic", "-bios", "default",
            "-device", "loader,file=bin/ucore.img,addr=0x80200000"]
    output = bytearray()
    reason = "timeout"
    with subprocess.Popen(args, cwd=source, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as guest:
        try:
            with selectors.DefaultSelector() as reader:
                reader.register(guest.stdout, selectors.EVENT_READ)
                deadline = monotonic() + timeout
                while monotonic() < deadline:
                    if not reader.select(max(0, deadline - monotonic())):
                        break
                    chunk = os.read(guest.stdout.fileno(), 65536)
                    if not chunk:
                        reason = "guest exited"
                        break
                    output.extend(chunk)
                    if DONE in output:
                        reason = "observed cleanup marker; test runner terminated QEMU"
                        break
                    if b"kernel panic" in output or b"user panic" in output:
                        reason = "panic"
                        break
        finally:
            if guest.poll() is None:
                guest.terminate()
            try:
                tail, _ = guest.communicate(timeout=3)
            except subprocess.TimeoutExpired:
                guest.kill()
                tail, _ = guest.communicate()
            output.extend(tail)
            text = output.decode("utf-8", errors="replace").replace("\r", "")
            log.write_text("COMMAND: " + " ".join(args) + "\n" + text +
                           "\nSTOP: " + reason + "\nQEMU EXIT: " + str(guest.returncode) + "\n")
    return text


def prepare(source, cases):
    source.mkdir()
    for name in ("Makefile", "kern", "libs", "tools", "user"):
        path = ROOT / name
        if path.is_dir():
            shutil.copytree(path, source / name,
                            ignore=shutil.ignore_patterns("__pycache__"))
        else:
            shutil.copy2(path, source / name)
    if "b_interfaces" in cases:
        shutil.copy2(ROOT / "tools/b-lab6-user.c", source / "user/b_interfaces.c")
    if "c_lifecycle" in cases:
        shutil.copy2(ROOT / "tools/b-lab6-cow-user.c", source / "user/c_lifecycle.c")
    # Extract the teacher's complete RR test, without defining a fake Stride.
    teacher = (ROOT / "tools/test_lab6.c").read_text()
    teacher_rr = teacher[:teacher.index("void test_lab6_stride_scheduler(void)")]
    (source / "tools/b-teacher-rr.inc").write_text(teacher_rr)
    proc = source / "kern/process/proc.c"
    text = proc.read_text()
    entry = "static int\ninit_main(void *arg)\n{"
    assert text.count(entry) == 1, "init_main injection point changed"
    includes = ('#ifdef B_LAB6_RR_TESTS\n#include "../../tools/b-teacher-rr.inc"\n'
                '#include "../../tools/b-lab6-rr.inc"\n#endif\n'
                '#ifdef B_LAB6_COW_TESTS\n#include "../../tools/b-lab6-cow.inc"\n#endif\n')
    calls = ("\n#ifdef B_LAB6_RR_TESTS\n    test_lab6_rr_scheduler();\n"
             "    b_rr_tests();\n#endif\n#ifdef B_LAB6_COW_TESTS\n    c_vm_tests();\n#endif\n")
    proc.write_text(text.replace(entry, includes + entry + calls))
    sched = source / "kern/schedule/sched.c"
    text = sched.read_text()
    capture = "    current->need_resched = 0;\n"
    assert text.count(capture) == 1
    text = text.replace(capture,
        "#ifdef B_LAB6_RR_TESTS\n"
        "    bool b_expired = current->mm != NULL && current->state == PROC_RUNNABLE &&\n"
        "                     current->time_slice == 0 && current->need_resched;\n"
        "#endif\n" + capture)
    anchor = "    if (next != current) {\n"
    assert text.count(anchor) == 1
    trace = ("#ifdef B_LAB6_RR_TESTS\n"
             "        if (b_expired)\n"
             '            cprintf("B RR PREEMPT %d -> %d slice=0\\n", current->pid, next->pid);\n'
             "#endif\n")
    sched.write_text(text.replace(anchor, anchor + trace))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log-dir", required=True, type=Path)
    parser.add_argument("--case", action="append", choices=CASES)
    parser.add_argument("--policy", choices=("rr", "stride"), default="rr")
    args = parser.parse_args()
    if args.policy == "stride" and args.case and "b_interfaces" in args.case:
        parser.error("b_interfaces is an RR-specific preemption test")
    macro = "LAB6_SCHED_" + args.policy.upper()
    class_name = "RR_scheduler" if args.policy == "rr" else "stride_scheduler"
    logs = args.log_dir.resolve()
    logs.mkdir(parents=True, exist_ok=True)
    cases = args.case or [name for name in CASES if args.policy == "rr" or name != "b_interfaces"]
    tracked = [ROOT / "Makefile"]
    for folder in ("kern", "libs", "user", "tools"):
        tracked += [p for p in (ROOT / folder).rglob("*")
                    if p.is_file() and "__pycache__" not in p.parts]
    hashes = {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in tracked}
    manifest = {"base_commit": subprocess.check_output(
        ["git", "-c", "safe.directory=" + str(ROOT), "rev-parse", "HEAD"], cwd=ROOT).decode().strip(),
        "cases": cases, "source_sha256": hashes,
        "policy": macro, "temporary_instrumentation": True}
    (logs / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    with (logs / "environment.log").open("w") as env:
        for name in ("riscv64-unknown-elf-gcc", "qemu-system-riscv64", "make", "python3"):
            env.write("PATH: " + str(shutil.which(name)) + "\n"); env.flush()
            subprocess.run([name, "--version"], stdout=env, stderr=subprocess.STDOUT)
    with tempfile.TemporaryDirectory(prefix="nku-lab6-b-") as temp:
        source = Path(temp) / "source"
        prepare(source, cases)
        with (logs / "summary.log").open("w") as summary:
            for name in cases:
                flags = ["-D" + macro]
                if name == "b_interfaces": flags.append("-DB_LAB6_RR_TESTS")
                if name == "c_lifecycle": flags.append("-DB_LAB6_COW_TESTS")
                binary = "_binary_obj___user_" + name + "_out"
                flags += ["-DTEST=" + name, "-DTESTSTART=" + binary + "_start",
                          "-DTESTSIZE=" + binary + "_size"]
                # Force rebuilding the selectors whenever compile options change.
                (source / "kern/process/proc.c").touch()
                (source / "kern/schedule/sched.c").touch()
                command(["make", "-j4", "DEFS=" + " ".join(flags)], source,
                        logs / (name + "-build.log"))
                text = run_guest(source, logs / (name + "-qemu.log"), 35)
                expected = (*CASES[name], "sched class: " + class_name, DONE.decode())
                missing = [item for item in expected if item not in text]
                assert not missing and "kernel panic" not in text and "user panic" not in text, (
                    name, missing, "see QEMU log")
                if name == "b_interfaces":
                    preempted = set(re.findall(r"B RR PREEMPT (\d+) -> \d+ slice=0", text))
                    assert len(preempted) >= 2, "need timer preemption of multiple user processes"
                result = args.policy + "/" + name + ": PASS"
                print(result, flush=True)
                summary.write(result + "\n"); summary.flush()
    print("PASS:", args.policy, "regressions")


if __name__ == "__main__":
    main()
