#!/usr/bin/env python3
"""Run real Lab6 scheduling classes in isolated WSL/QEMU builds."""
import argparse
import csv
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
bench = runpy.run_path(str(ROOT / "tools/lab6-sched-bench.py"))
POLICIES = bench["POLICIES"]
EXPECTED = runpy.run_path(str(ROOT / "tools/check-lab6-b.py"))["CASES"]


def copy_tree(dest):
    dest.mkdir()
    for name in ("kern", "libs", "user", "tools"):
        shutil.copytree(ROOT / name, dest / name, ignore=shutil.ignore_patterns("__pycache__"))
    shutil.copy2(ROOT / "Makefile", dest)


def priority_rows(text, policy, run):
    children = dict(re.findall(r"child pid (\d+), acc (\d+), time \d+", text))
    rows = re.findall(r"main: pid (\d+), acc (\d+), time (\d+)", text)
    assert len(children) == len(rows) == len({r[0] for r in rows}) == 5
    assert all(children[pid] == acc and int(acc) > 0 for pid, acc, _ in rows)
    counts = [int(r[1]) for r in rows]
    result = " ".join(str((2 * x // counts[0] + 1) // 2) for x in counts)
    assert "sched result: " + result + "\n" in text
    assert all(f"set priority to {w}\n" in text for w in range(1, 7))
    return [[policy, run, w, pid, acc, time, int(acc) / sum(counts)]
            for w, (pid, acc, time) in enumerate(rows, 1)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log-dir", required=True, type=Path)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--only-tests", action="store_true")
    args = parser.parse_args()
    assert args.repeats > 0
    logs = args.log_dir.resolve()
    logs.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.pop("DEFS", None)
    with (logs / "environment.log").open("w") as f:
        for cmd in (["git", "rev-parse", "HEAD"], ["git", "status", "--short", "--untracked-files=no"],
                    ["riscv64-unknown-elf-gcc", "--version"], ["qemu-system-riscv64", "--version"]):
            subprocess.run(cmd, cwd=ROOT, check=True, stdout=f)
    cases = {"callbacks": ["hello"]}
    if not args.only_tests:
        cases.update({"default": ["hello", "exit", "yield", "forktest", "waitkill", "spin", "priority"],
                      "rr": ["priority"], "stride": ["hello"],
                      "sjf": ["hello", "exit", "yield", "forktest"], "hrrn": ["hello", "exit"],
                      "cfs": ["hello", "forktest", "yield", "waitkill", "spin", "priority"]})
    with tempfile.TemporaryDirectory(prefix="lab6-c-") as tmp, (logs / "validation.log").open("w") as valid, \
            (logs / "priority.csv").open("w", newline="") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(["policy", "run", "weight", "pid", "acc", "main_ms", "share"])
        for mode, tests in cases.items():
            dest = Path(tmp) / mode
            copy_tree(dest)
            policy = "stride" if mode in ("callbacks", "default") else mode
            if mode == "callbacks":
                shutil.copy2(ROOT / "tools/lab6-c-tests.inc", dest / "kern/schedule/c_tests.c")
                path = dest / "kern/process/proc.c"
                anchor = "static int\ninit_main(void *arg)\n{"
                path.write_text(bench["replace_once"](path.read_text(), anchor,
                    anchor + "\n    extern void lab6_c_tests(void);\n    lab6_c_tests();"))
            for case in tests:
                name = mode + "-" + case
                flags = env.copy()
                if mode not in ("callbacks", "default"):
                    flags["DEFS"] = "-DLAB6_SCHED_" + policy.upper()
                with (logs / (name + "-build.log")).open("w") as f:
                    cmd = ["make", "-j4", "build-" + case]
                    print("DEFS=" + flags.get("DEFS", ""), *cmd, file=f, flush=True)
                    subprocess.run(cmd, env=flags, cwd=dest, check=True, stdout=f,
                                   stderr=subprocess.STDOUT, timeout=120)
                for run in range(1, (args.repeats if case == "priority" else 1) + 1):
                    text = bench["run"](dest, logs / f"{name}-{run}.log", b"init check memory pass.")
                    assert "sched class: " + POLICIES[policy][2] in text
                    assert "all user-mode processes have quit." in text
                    assert f'name = "{case}".' in text
                    if mode == "callbacks":
                        assert "C callbacks PASS" in text
                    if case == "priority":
                        writer.writerows(priority_rows(text, policy, run))
                    else:
                        assert all(marker in text for marker in EXPECTED[case]), name
                    message = f"PASS {name} run={run}"
                    print(message, file=valid, flush=True)
                    print(message, flush=True)


if __name__ == "__main__":
    main()
