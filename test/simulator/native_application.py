#!/usr/bin/env python3
"""F46b2a native SD application/restart, account isolation and deliberate local cuts."""
from pathlib import Path
import hashlib
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3'):
    raise SystemExit('Unrecognized simulator profile')
out = root / 'reports' / profile
out.mkdir(parents=True, exist_ok=True)
spec = importlib.util.spec_from_file_location('native_recovery', root / 'src/booksync/server/bookorbit/recovery.py')
recovery = importlib.util.module_from_spec(spec)
spec.loader.exec_module(recovery)
processes = 0
records_checked = 0


def inspect(sd):
    global records_checked
    for name in ('native-app.progress-capture', 'native-app.state-capture', 'native-app.state', 'native-app.position',
                 'native-app.annotations', 'native-app.reply'):
        path = sd / '.booksync' / name
        if path.exists():
            with path.open('rb') as stream:
                recovery.inspect_stream(stream)
            records_checked += 1
    for path in [*(sd / '.booksync' / 'native-workspace').rglob('*'), *(sd / '.booksync' / 'provider').rglob('*')]:
        if path.is_file() and not path.name.endswith(('.tmp', '.bak', '.row')):
            with path.open('rb') as stream:
                recovery.inspect_stream(stream)
            records_checked += 1


def native_bytes(sd):
    return {path.relative_to(sd).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in (sd / '.crosspoint').rglob('*') if path.is_file()}


with tempfile.TemporaryDirectory(prefix='booksync-native-app-', dir=out) as temporary:
    directory = Path(temporary)
    captured = directory / 'captured'
    (captured / 'Books').mkdir(parents=True)
    (captured / '.crosspoint').mkdir()
    shutil.copyfile(root / 'test/epubs/test_br_section_break.epub', captured / 'Books/Synthetic.epub')
    prefix = struct.pack('<HHHIBBI', 0, 2, 10, 123, 0xc5, 1, 7)
    (captured / '.crosspoint/native-progress.bin').write_bytes(prefix + struct.pack('<I', zlib.crc32(prefix)))
    (captured / '.crosspoint/native-progress.bin.bak').write_bytes(b'retained native backup\0bytes')
    (captured / '.crosspoint/native-legacy.bin').write_bytes(b'retained legacy observations\0unknown fields')
    revision = hashlib.sha256((captured / 'Books/Synthetic.epub').read_bytes()).hexdigest()
    original_native = native_bytes(captured)

    def run(sd, mode, label, cut=None, reject=False):
        global processes
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CROSSPOINT_SIM_SD=str(sd),
                   BOOKSYNC_NATIVE_APPLICATION_SCENARIO=mode, BOOKSYNC_NATIVE_APPLICATION_REVISION=revision)
        if cut is not None:
            env['BOOKSYNC_NATIVE_APPLICATION_CUT'] = str(cut)
        before = None
        if reject:
            env['BOOKSYNC_NATIVE_APPLICATION_GUARD'] = '1'
        # One deadline covers boot, the guard handshake and execution. A hung
        # fixture is killed and reported once, never allowed to leak a process.
        deadline = time.monotonic() + 90
        with subprocess.Popen([str(root / '.pio/build' / profile / 'program')], cwd=directory, env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as child:
            try:
                if reject:
                    while not (sd / 'native-app.guard-ready').exists():
                        if child.poll() is not None or time.monotonic() >= deadline:
                            raise RuntimeError('Native rejection guard did not become ready')
                        time.sleep(.01)
                    before = {path.name: path.read_bytes() for path in (sd / '.booksync').iterdir() if path.is_file()}
                    (sd / 'native-app.guard-continue').touch()
                stdout, stderr = child.communicate(timeout=max(.01, deadline - time.monotonic()))
            except BaseException:
                child.kill()
                stdout, stderr = child.communicate()
                (out / f'native-application-{label}.log').write_text(stdout + stderr)
                raise
            result = subprocess.CompletedProcess(child.args, child.returncode, stdout, stderr)
        processes += 1
        log = result.stdout + result.stderr
        (out / f'native-application-{label}.log').write_text(log)
        expected = 86 if cut is not None else 0
        if result.returncode != expected or (cut is None and 'BookSync native application scenario PASS' not in log):
            raise SystemExit(f'F46b2a failed: {profile} {label}; see retained log')
        current_native = native_bytes(sd)
        if (any(current_native.get(k) != v for k, v in original_native.items()) if mode.startswith('provider-') else current_native != original_native):
            raise SystemExit(f'F46b2a changed native reader bytes: {profile} {label}')
        if reject:
            after = {path.name: path.read_bytes() for path in (sd / '.booksync').iterdir() if path.is_file()}
            if before != after:
                changed = sorted(name for name in before.keys() | after.keys() if before.get(name) != after.get(name))
                names = ','.join(re.sub(r'[a-fA-F0-9]{16,}', '<token>', name) for name in changed)
                raise SystemExit(f'Rejected native application mutated private authority: {mode}; files={names}')
        return log

    run(captured, 'capture', 'capture')
    inspect(captured)
    # Start invariance checks from a complete recovery pair. A cold boot may
    # repair a missing identical backup; that is independent of rejected native
    # application. Keep comparing every private file byte-for-byte below.
    control = captured / '.booksync/refresh.control'
    backup = captured / '.booksync/refresh.control.bak'
    if control.exists() and not backup.exists():
        shutil.copyfile(control, backup)
    baseline = directory / 'baseline'
    shutil.copytree(captured, baseline)
    log = run(baseline, 'apply', 'apply')
    checkpoints = int(re.search(r'checkpoints=(\d+)', log).group(1))
    if checkpoints < 12:
        raise SystemExit('Missing native application cut checkpoints')
    inspect(baseline)
    run(baseline, 'restart', 'restart')
    inspect(baseline)
    cuts = sorted({0, 1, checkpoints // 3, checkpoints // 2, checkpoints - 2, checkpoints - 1})
    for cut in cuts:
        sd = directory / f'cut-{cut}'
        shutil.copytree(captured, sd)
        run(sd, 'apply', f'cut-{cut}', cut)
        run(sd, 'apply', f'recover-{cut}')
        run(sd, 'restart', f'replay-{cut}')
        inspect(sd)
    annotations = directory / 'annotations'
    shutil.copytree(captured, annotations)
    log = run(annotations, 'annotation-stage', 'annotation-stage')
    annotation_checkpoints = int(re.search(r'checkpoints=(\d+)', log).group(1))
    run(annotations, 'annotation-restart', 'annotation-restart')
    inspect(annotations)
    annotation_cuts = sorted({0, 1, annotation_checkpoints // 3, annotation_checkpoints // 2,
                              annotation_checkpoints - 2, annotation_checkpoints - 1})
    for cut in annotation_cuts:
        sd = directory / f'annotation-cut-{cut}'
        shutil.copytree(captured, sd)
        run(sd, 'annotation-stage', f'annotation-cut-{cut}', cut)
        run(sd, 'annotation-stage', f'annotation-recover-{cut}')
        run(sd, 'annotation-restart', f'annotation-replay-{cut}')
        inspect(sd)
    provider = directory / 'provider'
    shutil.copytree(captured, provider)
    log = run(provider, 'provider-apply', 'provider-apply')
    provider_checkpoints = int(re.search(r'checkpoints=(\d+)', log).group(1))
    inspect(provider)
    run(provider, 'provider-restart', 'provider-restart')
    provider_cuts = sorted({0, 1, provider_checkpoints // 3, provider_checkpoints // 2,
                            provider_checkpoints - 2, provider_checkpoints - 1})
    for cut in provider_cuts:
        sd = directory / f'provider-cut-{cut}'
        shutil.copytree(captured, sd)
        run(sd, 'provider-apply', f'provider-cut-{cut}', cut)
        run(sd, 'provider-apply', f'provider-recover-{cut}')
        run(sd, 'provider-restart', f'provider-replay-{cut}')
        inspect(sd)
    def private_authority(sd):
        # Refresh control rotates its own backup during normal application boot.
        # Rejection must preserve every file owned by the native application,
        # including nested provider/workspace records, independent of that boot work.
        base = sd / '.booksync'
        return {path.relative_to(base).as_posix(): path.read_bytes()
                for path in base.rglob('*') if path.is_file()
                and (path.relative_to(base).parts[0].startswith('native-app.')
                     or path.relative_to(base).parts[0] in ('native-workspace', 'provider'))}

    for mode in ('wrong-scope', 'account-switch', 'changed-source'):
        sd = directory / mode
        shutil.copytree(captured, sd)
        if mode == 'changed-source':
            book = sd / 'Books/Synthetic.epub'
            changed = bytearray(book.read_bytes())
            changed[-1] ^= 1
            book.write_bytes(changed)
        before = private_authority(sd)
        run(sd, mode, mode, reject=True)
        after = private_authority(sd)
        if before != after:
            raise SystemExit('Rejected native application mutated private authority')
        inspect(sd)
(out / 'native-application.json').write_text(json.dumps({
    'profile': profile, 'result': 'PASS', 'processes': processes, 'deliberate_cuts': len(cuts) + len(annotation_cuts) + len(provider_cuts),
    'annotation_reply_rows': 600, 'annotation_capture_keys': 1024,
    'workspace': 'real SD captures, staged replies and durable UUID intent/results; synthetic workspace fault port plus concrete native provider and real EPUB anchors',
    'recovery_records_checked': records_checked, 'native_reader_bytes': 'pre-existing files unchanged; only scoped native projection files created',
    'network': 'none; concrete SD providers receive normalized synthetic replies',
    'memory': 'Native fixtures do not measure ESP32 heap or task high-water'
}, indent=2) + '\n')
print(f'BookSync native application {profile}: {processes} processes, {len(cuts) + len(annotation_cuts) + len(provider_cuts)} deliberate cuts PASS')
