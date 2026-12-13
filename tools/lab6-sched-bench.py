#!/usr/bin/env python3
"""Isolated, common finite-job benchmark for the Lab6 scheduling classes.

Run in Linux/WSL. Source hooks are inserted only into a temporary copy.
All measured events are buffered in guest memory until the jobs are finished.
"""
import argparse
import csv
import difflib
from fractions import Fraction
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import statistics
import subprocess
import tempfile
from time import monotonic

ROOT = Path(__file__).resolve().parent.parent
POLICIES = {"rr": ("default_sched.c", "default_sched_class", "RR_scheduler"),
            "fifo": ("default_sched_fifo.c", "fifo_sched_class", "FIFO_scheduler"),
            "stride": ("default_sched_stride.c", "stride_sched_class", "stride_scheduler"),
            "sjf": ("default_sched_sjf.c", "sjf_sched_class", "SJF_scheduler"),
            "hrrn": ("default_sched_sjf.c", "hrrn_sched_class", "HRRN_scheduler"),
            "cfs": ("default_sched_cfs.c", "cfs_sched_class", "CFS_scheduler")}
SCENARIOS = ("equal", "long_first", "staggered", "short_last")


def replace_once(text, anchor, replacement):
    assert text.count(anchor) == 1, "hook location changed: " + anchor
    return text.replace(anchor, replacement)


def prepare(source, logs, policy):
    source.mkdir()
    for name in ("Makefile", "kern", "libs", "tools", "user"):
        path = ROOT / name
        if path.is_dir():
            shutil.copytree(path, source / name,
                            ignore=shutil.ignore_patterns("__pycache__"))
        else:
            shutil.copy2(path, source / name)
    include = "\n#ifdef LAB6_SCHED_BENCH\n#include <lab6_sched_bench.h>\n#endif\n"
    patches = []
    for name in ("kern/process/proc.c", "kern/schedule/sched.c", "kern/trap/trap.c"):
        path = source / name
        original = path.read_text()
        text = original.replace("#include <proc.h>", "#include <proc.h>" + include, 1)
        assert text != original
        if name.endswith("process/proc.c"):
            text = replace_once(text, "    wakeup_proc(proc);\n",
                "#ifdef LAB6_SCHED_BENCH\n    if (!lab6_bench_hold(proc))\n#endif\n"
                "    wakeup_proc(proc);\n")
            anchor = "static int\ninit_main(void *arg)\n{"
            text = replace_once(text, anchor,
                '#ifdef LAB6_SCHED_BENCH\n#include "../../tools/lab6-sched-bench.inc"\n#endif\n' +
                anchor + "\n#ifdef LAB6_SCHED_BENCH\n    lab6_bench_run();\n#endif")
        elif name.endswith("schedule/sched.c"):
            anchor = "        sched_class->enqueue(rq, proc);"
            text = replace_once(text, anchor,
                "#ifdef LAB6_SCHED_BENCH\n        lab6_bench_enqueue(proc);\n#endif\n" + anchor)
            anchor = "    current->need_resched = 0;"
            text = replace_once(text, anchor,
                "#ifdef LAB6_SCHED_BENCH\n    lab6_bench_schedule_begin(current);\n#endif\n" + anchor)
            anchor = "    next->runs++;"
            text = replace_once(text, anchor, anchor +
                "\n#ifdef LAB6_SCHED_BENCH\n    lab6_bench_dispatch(next);\n#endif")
            anchor = "    if (next != current) {"
            text = replace_once(text, anchor, anchor +
                "\n#ifdef LAB6_SCHED_BENCH\n        lab6_bench_switch(current, next);\n#endif")
        else:
            anchor = "        ticks++;"
            text = replace_once(text, anchor, anchor +
                "\n#ifdef LAB6_SCHED_BENCH\n        lab6_bench_tick();\n#endif")
        path.write_text(text)
        patches.extend(difflib.unified_diff(original.splitlines(True), text.splitlines(True),
                                           fromfile="a/" + name, tofile="b/" + name))
    (logs / (policy + "-instrumentation.patch")).write_text("".join(patches))


def build(source, flags, log):
    for name in ("kern/process/proc.c", "kern/schedule/sched.c", "kern/trap/trap.c"):
        (source / name).touch()
    args = ["make", "-j4", "DEFS=" + " ".join(flags)]
    with log.open("w") as f:
        f.write("COMMAND: " + " ".join(args) + "\n"); f.flush()
        result = subprocess.run(args, cwd=source, stdout=f, stderr=subprocess.STDOUT, timeout=120)
        f.write("\nEXIT: %d\n" % result.returncode)
    assert result.returncode == 0, "build failed: " + str(log)


def run(source, log, marker):
    args = ["qemu-system-riscv64", "-machine", "virt", "-nographic", "-bios", "default",
            "-device", "loader,file=bin/ucore.img,addr=0x80200000"]
    output = bytearray()
    reason = "timeout"
    with subprocess.Popen(args, cwd=source, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as proc:
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(proc.stdout, selectors.EVENT_READ)
                deadline = monotonic() + 45
                while monotonic() < deadline and selector.select(max(0, deadline - monotonic())):
                    chunk = os.read(proc.stdout.fileno(), 65536)
                    if not chunk:
                        reason = "guest exited"; break
                    output.extend(chunk)
                    if marker in output:
                        reason = "observed completion marker; host terminated QEMU"; break
                    if b"kernel panic" in output or b"user panic" in output:
                        reason = "panic"; break
        finally:
            if proc.poll() is None: proc.terminate()
            try:
                tail, _ = proc.communicate(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill(); tail, _ = proc.communicate()
            output.extend(tail)
    text = output.decode("utf-8", errors="replace").replace("\r", "")
    log.write_text("COMMAND: " + " ".join(args) + "\n" + text +
                   "\nSTOP: " + reason + "\nQEMU EXIT: " + str(proc.returncode) + "\n")
    assert marker.decode() in text and "panic" not in text.lower(), "guest failed: " + str(log)
    return text


def fields(line):
    return {key: int(value) for key, value in re.findall(r"(\w+)=(-?\d+)", line)}


def parse(text, policy, scenario, repetition, checksums):
    assert "sched class: " + POLICIES[policy][2] in text
    assert "FIFO TEST: order, reuse, ownership, empty and non-preemptive tick PASS" in text
    config = fields(next(line for line in text.splitlines() if line.startswith("BENCH_CONFIG ")))
    result = fields(next(line for line in text.splitlines() if line.startswith("BENCH_RESULT ")))
    jobs = [fields(line) for line in text.splitlines() if line.startswith("BENCH_JOB ")]
    events = [fields(line) for line in text.splitlines() if line.startswith("BENCH_EVENT ")]
    assert len(jobs) == 3 and {j['id'] for j in jobs} == {0, 1, 2}
    assert config['version'] == 1 and config['scenario'] == SCENARIOS.index(scenario)
    assert result['free_before'] == result['free_after']
    assert result['switches'] == sum(e['kind'] == 4 for e in events)
    assert all(e['a'] != e['b'] for e in events if e['kind'] == 4)
    pid_set = {j['pid'] for j in jobs}
    assert result['task_switches'] == sum(e['kind'] == 4 and e['a'] in pid_set and
                                        e['b'] in pid_set for e in events)
    assert sum(j['timer_ticks'] for j in jobs) > 0, "load must span timer interrupts"
    enqueued = {}
    queue, first_order, finish_order = [], [], []
    for e in events:
        if e['kind'] == 2:
            assert e['a'] not in queue; queue.append(e['a'])
            enqueued[e['a']] = e['tick']
        elif e['kind'] == 3:
            assert e['a'] in queue
            if policy in ('rr', 'fifo'): assert e['a'] == queue[0]
            if policy == 'sjf':
                expected = min(queue, key=lambda i: jobs[i]['estimate'])
                assert e['a'] == expected
            if policy == 'hrrn':
                expected = max(queue, key=lambda i: Fraction(
                    e['tick'] - enqueued[i], jobs[i]['estimate']))
                assert e['a'] == expected
            queue.remove(e['a'])
        elif e['kind'] == 5:
            finish_order.append(e['a'])
        elif e['kind'] == 6:
            assert e['a'] not in first_order
            first_order.append(e['a'])
    assert not queue and len(finish_order) == 3
    if scenario != 'staggered':
        assert max(j['ready'] for j in jobs) <= min(j['first'] for j in jobs)
    else:
        assert jobs[0]['ready'] < jobs[1]['ready'] < jobs[2]['ready']
        assert jobs[1]['ready'] < jobs[0]['finish'], "short job must arrive while long job is active"
    if policy in ('fifo', 'sjf', 'hrrn'):
        assert first_order == finish_order
        if scenario == 'staggered':
            assert jobs[0]['first'] < jobs[1]['ready'] < jobs[0]['finish']
        assert all(j['resched_requests'] == 0 and j['selections'] == 1 for j in jobs)
    if policy == 'fifo': assert first_order == finish_order == [0, 1, 2]
    if policy in ('rr', 'stride', 'cfs'): assert sum(j['resched_requests'] for j in jobs) > 0
    rows = []
    for j in jobs:
        assert j['ready'] <= j['first'] <= j['finish']
        key = (config['unit_iterations'], j['estimate'])
        if key in checksums: assert j['checksum'] == checksums[key], "unequal completed work"
        checksums[key] = j['checksum']
        scale = 1000 / config['timebase_hz']
        row = dict(policy=policy, scenario=scenario, run=repetition, **j)
        row.update(response_ms=(j['first'] - j['ready']) * scale,
                   turnaround_ms=(j['finish'] - j['ready']) * scale,
                   waiting_ms=j['waiting'] * scale)
        rows.append(row)
    metrics = dict(policy=policy, scenario=scenario, run=repetition,
                   response_ms=statistics.mean(r['response_ms'] for r in rows),
                   turnaround_ms=statistics.mean(r['turnaround_ms'] for r in rows),
                   waiting_ms=statistics.mean(r['waiting_ms'] for r in rows),
                   switches=result['switches'], task_switches=result['task_switches'],
                   first_order=first_order, finish_order=finish_order)
    return rows, metrics


def save_tables(logs, rows, metrics):
    with (logs / 'jobs.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0])); writer.writeheader(); writer.writerows(rows)
    (logs / 'runs.json').write_text(json.dumps(metrics, indent=2) + '\n')
    aggregate = []
    for policy, scenario in sorted({(m['policy'], m['scenario']) for m in metrics}):
        sample = [m for m in metrics if m['policy'] == policy and m['scenario'] == scenario]
        item = dict(policy=policy, scenario=scenario, repeats=len(sample))
        for key in ('response_ms', 'turnaround_ms', 'waiting_ms', 'switches', 'task_switches'):
            values = [m[key] for m in sample]
            item[key] = statistics.mean(values)
            item[key + '_stdev'] = statistics.stdev(values) if len(values) > 1 else 0
        aggregate.append(item)
    with (logs / 'summary.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(aggregate[0])); writer.writeheader(); writer.writerows(aggregate)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--log-dir', required=True, type=Path)
    parser.add_argument('--policies', nargs='+', choices=POLICIES, default=['rr', 'fifo'])
    parser.add_argument('--scenarios', nargs='+', choices=SCENARIOS, default=list(SCENARIOS))
    parser.add_argument('--repeats', type=int, default=3)
    parser.add_argument('--unit-iterations', type=int, default=20000000)
    parser.add_argument('--smoke', action='store_true', help='also run four ordinary FIFO user programs')
    args = parser.parse_args()
    assert args.repeats > 0 and 10000 <= args.unit_iterations <= 100000000
    logs = args.log_dir.resolve(); logs.mkdir(parents=True, exist_ok=True)
    for policy in args.policies:
        filename, symbol, _ = POLICIES[policy]
        file = ROOT / 'kern/schedule' / filename
        assert file.exists() and re.search(r'struct\s+sched_class\s+' + symbol + r'\s*=', file.read_text()), (
            'real policy implementation not available: ' + policy)
    sources = [ROOT / 'Makefile']
    for folder in ('kern', 'libs', 'user', 'tools'):
        sources += [p for p in (ROOT / folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts]
    manifest = dict(base_commit=subprocess.check_output(['git', '-c', 'safe.directory=' + str(ROOT),
        'rev-parse', 'HEAD'], cwd=ROOT).decode().strip(), policies=args.policies,
        scenarios=args.scenarios, repeats=args.repeats, unit_iterations=args.unit_iterations,
        source_sha256={str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources})
    (logs / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    with (logs / 'environment.log').open('w') as env:
        for name in ('riscv64-unknown-elf-gcc', 'qemu-system-riscv64', 'make', 'python3'):
            env.write('PATH: ' + str(shutil.which(name)) + '\n'); env.flush()
            subprocess.run([name, '--version'], stdout=env, stderr=subprocess.STDOUT)
    rows, metrics, checksums = [], [], {}
    with tempfile.TemporaryDirectory(prefix='nku-lab6-bench-') as tmp, (logs / 'validation.log').open('w') as valid:
        for policy in args.policies:
            source = Path(tmp) / policy
            prepare(source, logs, policy)
            macro = '-DLAB6_SCHED_' + policy.upper()
            if args.smoke and policy == 'fifo':
                for name in ('hello', 'exit', 'yield', 'forktest'):
                    prefix = '_binary_obj___user_' + name + '_out'
                    flags = [macro, '-DTEST=' + name, '-DTESTSTART=' + prefix + '_start',
                             '-DTESTSIZE=' + prefix + '_size']
                    build(source, flags, logs / ('fifo-smoke-' + name + '-build.log'))
                    text = run(source, logs / ('fifo-smoke-' + name + '.log'), b'init check memory pass.')
                    assert 'sched class: FIFO_scheduler' in text and name + ' pass.' in text
                    message = 'PASS fifo/smoke/' + name
                    print(message, flush=True); valid.write(message + '\n'); valid.flush()
            for scenario in args.scenarios:
                flags = [macro, '-DLAB6_SCHED_BENCH', '-DBENCH_SCENARIO=' + str(SCENARIOS.index(scenario)),
                         '-DBENCH_UNIT_ITERATIONS=' + str(args.unit_iterations)]
                build(source, flags, logs / (policy + '-' + scenario + '-build.log'))
                for repetition in range(1, args.repeats + 1):
                    filename = '%s-%s-run%d.log' % (policy, scenario, repetition)
                    text = run(source, logs / filename, b'BENCH_DONE')
                    job_rows, run_metrics = parse(text, policy, scenario, repetition, checksums)
                    rows += job_rows; metrics.append(run_metrics)
                    save_tables(logs, rows, metrics)
                    message = 'PASS %s/%s/%d response=%.3fms turnaround=%.3fms switches=%d' % (
                        policy, scenario, repetition, run_metrics['response_ms'],
                        run_metrics['turnaround_ms'], run_metrics['switches'])
                    print(message, flush=True); valid.write(message + '\n'); valid.flush()
    print('PASS: raw traces, per-job CSV and repeated-run summaries saved.')


if __name__ == '__main__':
    main()
