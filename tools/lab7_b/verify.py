#!/usr/bin/env python3
"""Run B's real-kernel subset in a fresh /tmp tree; never edit the source tree.

WSL/Linux, course toolchain on PATH:
  python3 tools/lab7_b/verify.py --scheduler rr
  python3 tools/lab7_b/verify.py --scheduler stride
The output directory retains sources, isolation diffs, hashes and raw logs.
This is NOT make grade and does not test C's philosopher implementation.
"""

import argparse
import difflib
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scheduler', choices=('rr', 'stride'), default='rr')
    parser.add_argument('--evidence-dir', type=Path,
                        help='copy logs/manifest to this new persistent directory')
    args = parser.parse_args()
    if args.evidence_dir is not None and args.evidence_dir.exists():
        parser.error('--evidence-dir must not already exist')
    source = Path(__file__).resolve().parents[2]
    output = Path(tempfile.mkdtemp(prefix='lab7-b-' + args.scheduler + '-'))
    tree = output / 'tree'
    print('Evidence directory: ' + str(output), flush=True)
    summary = {'scheduler': args.scheduler, 'source': str(source),
               'output': str(output), 'kind': 'B isolated subset, not make grade',
               'commands': [], 'result': 'FAIL'}

    def run(command, logfile, cwd=tree, env=None):
        with (output / logfile).open('w') as log:
            result = subprocess.run(command, cwd=cwd, env=env,
                                    stdout=log, stderr=subprocess.STDOUT)
        summary['commands'].append({'argv': command, 'log': logfile,
                                    'exit': result.returncode})
        if result.returncode:
            raise RuntimeError(logfile + ' failed: ' + str(result.returncode))

    def replace(path, text):
        old = path.read_text()
        path.write_text(text)
        diff = ''.join(difflib.unified_diff(old.splitlines(True), text.splitlines(True),
                       fromfile='original/' + str(path.relative_to(tree)),
                       tofile='isolated/' + str(path.relative_to(tree))))
        with (output / 'isolation.patch').open('a') as patch:
            patch.write(diff)

    try:
        # Match the Windows checkout's CRLF handling without editing Git config.
        git = ['git', '-c', 'safe.directory=' + str(source),
               '-c', 'core.autocrlf=true', '-c', 'core.filemode=false']
        run(git + ['rev-parse', 'HEAD'], 'base-commit.txt', source)
        run(git + ['status', '--short'], 'source-status.txt', source)
        run(git + ['diff', '--binary'], 'source.patch', source)
        inputs = ['kern/sync/monitor.c', 'kern/sync/monitor.h',
                  'kern/sync/check_sync.c', 'tools/test_lab7.c',
                  'tools/test_lab7.h', 'tools/inject.py', 'tools/grade.sh',
                  'tools/lab7_b/verify.py', 'tools/lab7_b/check_sync_b.c', 'Makefile']
        summary['input_sha256'] = {p: sha(source / p) for p in inputs}
        shutil.copytree(source, tree, ignore=shutil.ignore_patterns(
            '.git', 'obj', 'bin', 'docs', '.vscode', '__pycache__'))
        summary['tree_sha256_before_isolation'] = {
            str(p.relative_to(tree)): sha(p)
            for p in sorted(tree.rglob('*')) if p.is_file()}
        env = os.environ.copy()
        env.pop('DEFS', None)
        if args.scheduler == 'stride':
            env['DEFS'] = '-DLAB7_SCHED_STRIDE'
        with (output / 'environment.txt').open('w') as log:
            for command in (['uname', '-a'], ['lsb_release', '-ds'],
                            ['riscv64-unknown-elf-gcc', '--version'],
                            ['qemu-system-riscv64', '--version'],
                            ['make', '--version'], ['python3', '--version']):
                log.write('$ ' + ' '.join(command) + '\n')
                log.flush()
                subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
            log.write('DEFS=' + env.get('DEFS', '') + '\n')

        # First compile the actual B object before any isolation changes.
        run(['make', 'obj/kern/sync/monitor.o'], 'monitor-object.log', env=env)
        # The custom entry includes monitor.h twice, checking its guard too.
        replace(tree / 'kern/sync/check_sync.c',
                (source / 'tools/lab7_b/check_sync_b.c').read_text())
        makefile = tree / 'Makefile'
        text = makefile.read_text()
        anchor = 'KCFLAGS\t\t+='
        assert text.count(anchor) == 1
        text = text.replace(anchor, 'KINCLUDE += kern/test\nKSRCDIR += kern/test\n\n' + anchor)
        replace(makefile, text)
        testdir = tree / 'kern/test'
        testdir.mkdir()
        teacher = (source / 'tools/test_lab7.c').read_text()
        boundary = 'static test_lab7_phi_fn_t test_phi_test_fn;'
        assert teacher.count(boundary) == 1
        subset = teacher.split(boundary)[0]
        (testdir / 'test_lab7.c').write_text(subset)
        shutil.copyfile(source / 'tools/test_lab7.h', testdir / 'test_lab7.h')
        summary['teacher_subset_sha256'] = sha(testdir / 'test_lab7.c')
        (output / 'teacher-subset.c').write_text(subset)
        run(['make', '-j4'], 'build.log', env=env)
        summary['kernel_sha256'] = sha(tree / 'bin/kernel')
        summary['image_sha256'] = sha(tree / 'bin/ucore.img')

        command = ['qemu-system-riscv64', '-machine', 'virt', '-nographic',
                   '-bios', 'default', '-device',
                   'loader,file=bin/ucore.img,addr=0x80200000',
                   '-monitor', 'none', '-no-reboot']
        markers = ['[Test 1] Condition Variable: PASS (50/50)',
                   '[B extra] entrant priority/reuse/cleanup: PASS',
                   '[B extra] nested signalers/cleanup: PASS',
                   '[B isolated] condition-variable suite completed',
                   'hello pass.', 'init check memory pass.']
        start = time.monotonic()
        serial = output / 'qemu.log'
        success = False
        with serial.open('w') as log:
            process = subprocess.Popen(command, cwd=tree, env=env, stdin=subprocess.DEVNULL,
                                       stdout=log, stderr=subprocess.STDOUT)
            try:
                while time.monotonic() - start < 45:
                    content = serial.read_text(errors='replace')
                    if 'panic' in content.lower() or ': FAIL' in content:
                        break
                    if all(marker in content for marker in markers):
                        success = True
                        break
                    if process.poll() is not None:
                        break
                    time.sleep(0.1)
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
        summary['commands'].append({'argv': command, 'log': 'qemu.log',
                                    'exit': process.returncode,
                                    'host_stop': 'terminate after markers or failure/timeout'})
        summary['seconds'] = round(time.monotonic() - start, 3)
        summary['markers'] = {m: m in serial.read_text(errors='replace') for m in markers}
        if not success:
            raise RuntimeError('QEMU markers missing, panic/FAIL, early exit, or timeout')
        assert all(sha(source / p) == v for p, v in summary['input_sha256'].items())
        summary['result'] = 'PASS'
    except Exception as error:
        summary['error'] = str(error)
    finally:
        (output / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
        if args.evidence_dir is not None:
            shutil.copytree(output, args.evidence_dir,
                            ignore=shutil.ignore_patterns('tree'))
    print(json.dumps({'result': summary['result'], 'output': str(output),
                      'error': summary.get('error')}), flush=True)
    return 0 if summary['result'] == 'PASS' else 1


if __name__ == '__main__':
    raise SystemExit(main())
