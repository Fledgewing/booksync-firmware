#!/usr/bin/env python3
"""Augment the shared size gate with partition validation and ELF evidence."""
import argparse
import csv
import hashlib
import json
import re
from pathlib import Path
import subprocess
import struct
import sys

from size_report import main as size_main


def partition_sizes(path):
    rows = csv.reader(line for line in path.read_text().splitlines()
                      if line.strip() and not line.lstrip().startswith('#'))
    return [int(row[4].strip(), 0) for row in rows if row[1].strip() == 'app']


def validate_partitions(path, config):
    sizes = partition_sizes(path)
    if len(sizes) != 2 or any(n != config['app_slot_bytes'] for n in sizes):
        raise ValueError('partition map must contain two matching budgeted application slots')


def validate_partition_binary(path, config):
    data = path.read_bytes()
    apps = []
    for offset in range(0, len(data) - 31, 32):
        magic, kind, subtype, address, size = struct.unpack_from('<HBBII', data, offset)
        if magic == 0x50aa and kind == 0:
            apps.append((subtype, address, size))
    expected = [(0x10, 0x10000, config['app_slot_bytes']),
                (0x11, 0x650000, config['app_slot_bytes'])]
    if apps != expected:
        raise ValueError('built application partitions differ from the budgeted map')


def saved_change_journal_stack(text):
    # GCC LTO records use an unqualified name; non-LTO diagnostics may include
    # the C++ signature. Require the new method's own final emitted frame.
    records = [line for line in text.splitlines()
               if re.search(r'LifecycleJournal\.cpp:[0-9]+:[0-9]+:(?:.*::)?usage(?:\t|\(|[.$])', line)]
    if not records:
        raise RuntimeError('missing final saved-change journal usage stack evidence')
    for line in records:
        fields = line.split('\t')
        if len(fields) != 3 or not fields[1].isdigit() or int(fields[1]) > 512 or fields[2] != 'static':
            raise RuntimeError('saved-change journal usage frame exceeds static 512-byte gate: ' + line)
    return '\n'.join(records) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('environment', choices=('x4-pro', 'x4-classic', 'default'))
    parser.add_argument('--collect-baseline', action='store_true',
                        help='collect reserve/partition/map-checked evidence before an explicit baseline refresh')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    config = json.loads(Path(__file__).with_name('budgets.json').read_text())
    validate_partitions(root / 'partitions.csv', config)
    build = root / '.pio/build' / args.environment
    out = root / 'reports' / args.environment
    for name in ('firmware.bin', 'firmware.elf', 'firmware.map', 'partitions.bin'):
        if not (build / name).is_file() or not (build / name).stat().st_size:
            raise SystemExit(f'missing build evidence: {name}')
    # Hardware compiler gate emits per-function frame evidence for F39. Keep it
    # separate from unavailable runtime task high-water measurements.
    frames = []
    for name in ('PersonalReading', 'ReadingStats', 'widgets/Continue', 'widgets/BookList', 'widgets/Library', 'widgets/Lists', 'widgets/PersonalWidgets'):
        paths = list((build / 'src/booksync/services').glob(name + '*.su'))
        if not paths:
            raise SystemExit(f'missing reading stack evidence: {name}')
        for path in paths:
            frames.append(path.read_text())
    out.mkdir(parents=True, exist_ok=True)
    (out / 'reading-stack-usage.txt').write_text(''.join(frames))
    controls_frames = []
    for name in ('SettingsControls', 'SettingsSecurity', 'CardControls', 'FontAssets', 'ReaderTools'):
        paths = list((build / 'src/booksync/services').glob(name + '*.su'))
        if not paths:
            raise SystemExit(f'missing C4 controls stack evidence: {name}')
        for path in paths:
            controls_frames.append(path.read_text())
    (out / 'controls-stack-usage.txt').write_text(''.join(controls_frames))

    reminder_frames = []
    for area, name in (('services', 'Reminders'), ('services', 'RemindersFacade'),
                       ('storage', 'RemindersStore'), ('system', 'RemindersRuntime'),
                       ('services', 'RemindersFormat'), ('system', 'ReminderPresenter'), ('system', 'ReminderText'),
                       ('system', 'ReminderSettingsScreen'), ('ui/reminders', 'Settings'), ('ui/reminders', 'DueSheet')):
        paths = list((build / 'src/booksync' / area).glob(name + '*.su'))
        if not paths:
            raise SystemExit(f'missing reminder stack evidence: {name}')
        for path in paths:
            reminder_frames.append(path.read_text())
    (out / 'reminders-stack-usage.txt').write_text(''.join(reminder_frames))
    # C3 emits these frames at LTO; S3 can emit ordinary object-code frames.
    # Prefer final LTO records per source, with emitted TU records as fallback.
    recovery_bounds = {'Recovery.cpp': 256, 'RecoveryStore.cpp': 512,
                       'RecoveryRuntime.cpp': 256, 'RecoveryScreen.cpp': 1024,
                       'StorageScreen.cpp': 1024}
    recovery_records = {}
    def recovery_lines(paths, wanted):
        for path in paths:
            for line in path.read_text().splitlines():
                fields = line.split('\t')
                source = fields[0].split(':', 1)[0].replace('\\', '/')
                name = source.rsplit('/', 1)[-1]
                if name not in wanted or '/booksync/' not in '/' + source:
                    continue
                if len(fields) != 3 or not fields[1].isdigit() or fields[2] != 'static' or int(fields[1]) > recovery_bounds[name]:
                    raise SystemExit('recovery frame exceeds its static gate: ' + line)
                recovery_records.setdefault(name, []).append(line + '\n')
    recovery_lines(sorted(build.glob('firmware.elf.ltrans*.su')), recovery_bounds)
    missing = set(recovery_bounds) - recovery_records.keys()
    recovery_lines(sorted((build / 'src/booksync').rglob('*.su')), missing)
    missing = set(recovery_bounds) - recovery_records.keys()
    if missing:
        raise SystemExit('missing final recovery stack evidence: ' + ', '.join(sorted(missing)))
    (out / 'recovery-stack-usage.txt').write_text(''.join(''.join(recovery_records[name]) for name in sorted(recovery_bounds)))
    # C3 LTO defers some diagnostics. Recheck final frames as well as the
    # compiler's per-TU gates; report the existing SDK chunk separately.
    update_bounds = {'UpdateRuntime.cpp': 256, 'UpdateFlow.cpp': 256,
                     'UpdateFetch.cpp': 256, 'UpdateStage.cpp': 256,
                     'UpdateNetwork.cpp': 512, 'UpdateScreen.cpp': 512}
    update_records = {}
    def update_lines(paths, wanted):
        for path in paths:
            for line in path.read_text().splitlines():
                fields = line.split('\t')
                source = fields[0].split(':', 1)[0].replace('\\', '/')
                name = source.rsplit('/', 1)[-1]
                if name not in wanted or '/booksync/' not in '/' + source:
                    continue
                if len(fields) != 3 or not fields[1].isdigit() or fields[2] != 'static' or int(fields[1]) > update_bounds[name]:
                    raise SystemExit('update application frame exceeds its unchanged gate: ' + line)
                update_records.setdefault(name, []).append(line + '\n')
    update_lines(sorted(build.glob('firmware.elf.ltrans*.su')), update_bounds)
    update_lines(sorted((build / 'src/booksync').rglob('*.su')), set(update_bounds) - update_records.keys())
    if set(update_bounds) - update_records.keys():
        raise SystemExit('missing live update frame evidence: ' + ', '.join(sorted(set(update_bounds)-update_records.keys())))
    (out / 'update-runtime-stack-usage.txt').write_text(''.join(''.join(update_records[name]) for name in sorted(update_bounds)))
    sdk_records = []
    sdk_paths = list(build.glob('firmware.elf.ltrans*.su')) + list(build.rglob('HalHttp.cpp.su'))
    for path in sdk_paths:
        for line in path.read_text().splitlines():
            fields = line.split('\t')
            source = fields[0].split(':', 1)[0].replace('\\', '/').rsplit('/', 1)[-1]
            if source not in ('HalHttp.cpp', 'HalHttpOpen.h', 'SecureHttpClient.h'):
                continue
            if len(fields)!=3 or not fields[1].isdigit() or fields[2]!='static' or int(fields[1])>2304:
                raise SystemExit('shared SDK HTTP frame exceeds its explicit 2304-byte gate: '+line)
            sdk_records.append(line+'\n')
    if not sdk_records:
        raise SystemExit('missing shared SDK HTTP frame evidence')
    (out / 'http-sdk-stack-usage.txt').write_text(''.join(sdk_records))
    validate_partition_binary(build / 'partitions.bin', config)
    subprocess.run([sys.executable, str(root / 'tools/test/test-home-map.py'),
                    str(build / 'firmware.map')], check=True)
    sys.argv = [sys.argv[0], '--environment', args.environment, '--bin', str(build / 'firmware.bin'),
                '--log', str(root / 'reports' / f'{args.environment}.log'), '--out', str(out)]
    status = size_main()
    if status:
        return status
    # Toolchain executables are selected from the exact environment's installed packages.
    prefix = 'riscv32-esp-elf' if args.environment == 'default' else 'xtensa-esp32s3-elf'
    core = Path(__import__('os').environ.get('PLATFORMIO_CORE_DIR', Path.home() / '.platformio'))
    versions = {}
    from retired_writers import check, annotation_stack_usage, demangle_symbols
    for tool, flags, name in [('size', ['-A'], 'sections.txt'),
                              ('nm', ['-C', '--print-size', '--size-sort', '--radix=d'], 'symbols.txt')]:
        candidates = sorted((core / 'packages').glob(f'*/bin/{prefix}-{tool}'))
        if not candidates:
            raise SystemExit(f'missing toolchain evidence tool: {prefix}-{tool}')
        result = subprocess.run([str(candidates[0]), *flags, str(build / 'firmware.elf')],
                                check=True, capture_output=True, text=True)
        output = result.stdout
        if tool == 'nm':
            (out / 'symbols-raw.txt').write_text(output)
            output = demangle_symbols(output, str(candidates[0]).removesuffix('nm') + 'c++filt')
        (out / name).write_text(output)
        versions[tool] = subprocess.check_output([str(candidates[0]), '--version'], text=True).splitlines()[0]
    nm = sorted((core / 'packages').glob(f'*/bin/{prefix}-nm'))[0]
    check(build / 'firmware.elf', nm, build / 'firmware.map', args.environment)
    native_frames = annotation_stack_usage(build)
    (out / 'native-annotation-stack-usage.txt').write_text(native_frames)
    with (out / 'saved-changes-stack-usage.txt').open('a') as stream:
        stream.write(saved_change_journal_stack(native_frames))
    receipt = {'commit': subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
               'toolchain': versions,
               'submodules': subprocess.check_output(['git', 'submodule', 'status', '--recursive'], text=True).splitlines(),
               'inputs': {p: hashlib.sha256((root / p).read_bytes()).hexdigest() for p in
                          ('platformio.ini', 'partitions.csv', 'tools/ci/budgets.json', 'tools/ci/simulator.json')},
               'artifacts': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in build.iterdir()
                             if p.name in ('firmware.bin', 'firmware.elf', 'firmware.map', 'partitions.bin')}}
    (out / 'inputs.json').write_text(json.dumps(receipt, indent=2) + '\n')
    if not args.collect_baseline:
        from size import report
        report(args.environment)
    return 0


if __name__ == '__main__':
    sys.exit(main())
