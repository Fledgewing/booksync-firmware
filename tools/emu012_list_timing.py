#!/usr/bin/env python3
"""Accurate-timing copied-catalog list regression; complements, never replaces emu012 all."""
import argparse
import hashlib
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import socket
import time

ROOT = Path(__file__).resolve().parents[1]
m = None


def adapter():
    loader = importlib.machinery.SourceFileLoader('emu012_lists', str(ROOT / 'tools/emu012'))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


FIELDS = ('panel', 'root', 'offset', 'rows', 'state', 'ms', 'queryMs', 'paintMs', 'displayMs')
DRAW = re.compile(r'\[BSLIST\] Draw ' + ' '.join(name + r'=(\d+)' for name in FIELDS) + r'\s*$')


def draws(log):
    return [dict(zip(FIELDS, map(int, match.groups()))) for line in log.splitlines()
            if (match := DRAW.search(line))]


def qualify(rows, device, intervals=None):
    limit = 2000 if device == 'x4pro' else 4000
    expected = [(3, 0, 0, 5), (3, 0, 5, 5), (3, 0, 0, 5),
                (4, 1, 0, 3), (4, 1, 3, 3), (4, 1, 0, 3),
                (4, 2, 0, 3), (4, 2, 3, 3), (4, 2, 0, 3)]
    reasons = []
    if intervals is not None and (len(intervals) != len(expected) or any(
            row['observationUpperMs'] > limit + 1000 for row in intervals)):
        reasons.append('queued-input-or-observation-latency')
    if len(rows) != len(expected):
        reasons.append('list-draw-evidence-incomplete')
    for row, (panel, root, offset, count) in zip(rows, expected):
        if (row['panel'], row['root'], row['offset'], row['rows'], row['state']) != (panel, root, offset, count, 1):
            reasons.append('list-page-or-swipe-regression')
        if row['ms'] > limit:
            reasons.append('list-latency-budget')
    return {'ok': not reasons, 'reasons': sorted(set(reasons)), 'maximumMs': limit, 'draws': rows}


def guest_mark(session, name):
    response = session.command('do', 'mark:' + name)
    rows = [json.loads(line) for line in response.splitlines() if line.startswith('{')]
    return max(row['guest_ms'] for row in rows if isinstance(row.get('guest_ms'), (int, float)))


def page_counter(text):
    pairs = re.findall(r'([0-9Il|]+)\s*/\s*(\d+)', text)
    return next(((int(a.replace('I', '1').replace('l', '1').replace('|', '1')), int(b))
                 for a, b in reversed(pairs) if int(b) > 10), None)


def request_x3_catalog(session):
    """Exercise the shared screen without enabling excluded C3 Home widgets.

    Set only the existing navigation-request byte while this owned synthetic
    guest is stopped. The main loop still constructs, queries and renders the
    real activity. No catalog, result, timing or progress memory is changed.
    """
    if session.args.device != 'x3' or not session.capture or getattr(session.args, 'signed_identity', True):
        raise ValueError('owned synthetic X3 required')
    binary = session.args.binary
    elf = binary.with_suffix('.elf')
    if hashlib.sha256(elf.read_bytes()).digest() != binary.read_bytes()[176:208]:
        raise ValueError('matching catalog ELF required')
    nm = Path.home() / '.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf-nm'
    symbols = m.quiet([nm, '-S', elf])
    matches = re.findall(r'^([0-9a-f]+) 0*1 [bB] _ZN8booksync12_GLOBAL__N_116catalogRequestedE(?:\.lto_priv\.\d+)?$', symbols, re.M)
    if len(matches) != 1:
        raise ValueError('catalog request symbol unavailable')
    address = int(matches[0], 16)
    endpoint = session.directory / 'catalog-gdb.sock'
    session.command('do', 'hmp:gdbserver unix:' + str(endpoint) + ',server=on,wait=off')
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.settimeout(15)
        client.connect(str(endpoint))

        def packet():
            while True:
                byte = client.recv(1)
                if not byte:
                    raise ValueError('debug response ended')
                if byte == b'$':
                    break
            body = bytearray()
            while (byte := client.recv(1)) != b'#':
                if not byte:
                    raise ValueError('debug response ended')
                body += byte
            checksum = bytearray()
            while len(checksum) < 2:
                part = client.recv(2 - len(checksum))
                if not part:
                    raise ValueError('debug checksum ended')
                checksum += part
            if int(checksum, 16) != sum(body) % 256:
                raise ValueError('debug response checksum')
            client.sendall(b'+')
            return bytes(body)

        def command(body):
            client.sendall(b'$' + body + b'#' + format(sum(body) % 256, '02x').encode())
            return packet()

        if not command(b'?').startswith((b'T', b'S')):
            raise ValueError('guest did not stop')
        if command(('M%x,1:01' % address).encode()) != b'OK':
            raise ValueError('navigation request write failed')
        if command(b'D') != b'OK':
            raise ValueError('guest detach failed')
    session.command('do', 'wait:1')


def exercise(session, output, _steps):
    touch = session.args.device == 'x4pro'
    nav = json.loads((ROOT / 'tools/emu012-data' / (session.args.device + '.json')).read_text())
    # Same retained-card initialization as the maintained loaded tour.
    if touch:
        for _ in range(8):
            text, _ = m.capture_text(session, 'list-home-navigation')
            if re.search(r'(?m)^Home\s*$', text):
                session.command('do', *nav['settings'], 'wait:3', *nav['back'], 'wait:3')
                break
            session.command('do', *nav['back'])
    m.ensure_home(session, output)
    if touch:
        for _ in range(20):
            text, _ = m.capture_text(session, 'list-library-navigation')
            if re.search(r'(?m)^Library\s*$', text):
                break
            session.command('do', 'touch:90%,97%')
        else:
            raise ValueError('library-page-unavailable')
    else:
        request_x3_catalog(session)
    if touch:
        session.command('do', *nav['library'])
    for _ in range(12):
        text, shot = m.capture_text(session, 'list-library-entry')
        if re.search(r'Authors.*Series.*On card', text, re.I | re.S):
            m.r.shutil.copyfile(shot, output / 'list-library.png')
            break
        if re.search(r'A familiar place for your books|Use saved books', text, re.I):
            session.command('do', 'touch:240,416' if touch else 'press:confirm')
    else:
        raise ValueError('catalog-dashboard-unavailable')
    session.command('do', *(['touch:120,560'] if touch else ['press:confirm']))
    m.screen(session, output, 'list-browse', r'All books.*Collections')
    intervals = []
    selected = []
    browse_focus = 0

    def capture(name):
        session.command('do', 'wait:0.1', 'shot:' + name)
        shots = sorted((session.out / 'shots').glob(name + '*.png'), key=lambda p: p.stat().st_mtime_ns)
        return m.ocr(shots[-1]), shots[-1]

    def ready(name, title, page, root, offset, began, cutoff):
        for _ in range(1200):
            text, shot = (m.capture_text(session, name + '-probe') if getattr(session.args, 'baseline', False) else capture(name + '-probe'))
            counter = page_counter(text)
            matches = [row for row in draws(session.log())[cutoff:] if row['root'] == root and row['offset'] == offset]
            if (matches or getattr(session.args, 'baseline', False)) and re.search(title, text, re.I) and not re.search('Loading saved data', text, re.I) and counter and counter[0] == page:
                ended = guest_mark(session, name + '-visible')
                session.command('do', 'heap:lists-' + name.lower())
                m.r.shutil.copyfile(shot, output / (name + '.png'))
                intervals.append({'case': name, 'inputGuestMs': began, 'observedGuestMs': ended,
                                  'observationUpperMs': ended - began - (950 if name.endswith('-previous') and touch else 0), 'page': counter[0], 'pages': counter[1]})
                if matches:
                    selected.append(matches[-1])
                (output / 'list-timing-progress.json').write_text(json.dumps(
                    {'draws': selected, 'screenIntervals': intervals, 'complete': False}, indent=2) + '\n')
                return
        raise ValueError('list-page-not-drawn')

    cases = [(0, 'All books', 0, 5), (1, 'Authors', 6, 3), (2, 'Series', 7, 3)]
    baseline = getattr(session.args, 'baseline', False)
    for root, title, browse_index, row_count in (cases[:1] if baseline else cases):
        if not touch:
            session.command('do', *(['press:right'] * (browse_index - browse_focus)))
            browse_focus = browse_index
        cutoff = len(draws(session.log()))
        began = guest_mark(session, 'list-open')
        if touch:
            session.command('do', 'touch:120,140' if root == 0 else 'touch:120,450' if root == 1 else 'touch:350,450')
        else:
            session.command('do', 'press:confirm')
        ready(title.replace(' ', '-') + '-first', title, 1, root, 0, began, cutoff)
        if not touch:
            session.command('do', *(['press:right'] * (row_count + 1)))
        cutoff = len(draws(session.log()))
        began = guest_mark(session, 'list-next')
        session.command('do', *(['touch:90%,97%' if baseline else 'swipe:up:250'] if touch else ['press:confirm']))
        ready(title.replace(' ', '-') + '-next', title, 2, root, row_count, began, cutoff)
        if baseline:
            break
        if not touch:
            session.command('do', *(['press:right'] * (row_count + 1)))
        cutoff = len(draws(session.log()))
        began = guest_mark(session, 'list-previous')
        session.command('do', *(['swipe:down:950'] if touch else ['press:confirm']))
        ready(title.replace(' ', '-') + '-previous', title, 1, root, 0, began, cutoff)
        session.command('do', *nav['back'])
        m.screen(session, output, 'list-browse-return', r'All books.*Collections')
    result = qualify(selected, session.args.device, intervals)
    result.update({'mode': 'accurate', 'syntheticOnly': True, 'screenIntervals': intervals,
                   'swipeInput': touch and not baseline, 'baselineOnly': baseline, 'catalogBooks': 10020,
                   'entry': 'Home Library card' if touch else 'existing catalog navigation request (synthetic debugger)'})
    (output / 'list-timing.json').write_text(json.dumps(result, indent=2) + '\n')
    return {'screensVerified': True, 'listTiming': result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--device', choices=('x4pro', 'x3'), default='x4pro')
    parser.add_argument('--synthetic-state', type=Path, required=True)
    parser.add_argument('--fixture-state', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=14400)
    parser.add_argument('--baseline', action='store_true', help='measure first All books page and footer/button turn; diagnostic only, never qualifies')
    ns = parser.parse_args()
    global m
    m = adapter()
    os.umask(0o077)
    stamp = time.strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid())
    output = m.BASE / 'emu-runs' / ('list-timing-' + stamp)
    state = output / 'state'
    binary = ns.binary.resolve()
    frozen = output / 'binary'
    frozen.mkdir(parents=True)
    for name in ('firmware.bin', 'firmware.elf', 'firmware.map', 'partitions.bin'):
        shutil.copyfile(binary if name == 'firmware.bin' else binary.parent / name, frozen / name)
    binary = frozen / 'firmware.bin'
    port = m.clone_synthetic(ns.synthetic_state, ns.device, state, allow_x3=ns.device == 'x3')
    proxy = m.start_test_proxy(False, m.fixture_ports(ns.fixture_state), port)
    args = m.arguments(state, ns.device, output, binary, True, ns.timeout)
    args.signed_identity = False
    args.test_port = port
    args.baseline = ns.baseline
    m.tour_or_stress = exercise
    try:
        result = m.drive(args, binary, 'lists', ['tour'])
    finally:
        proxy.shutdown()
        proxy.server_close()
    timing = result.get('evidence', {}).get('listTiming', {})
    report = {'ok': result['ok'] and timing.get('ok', False), 'headBinarySHA256': result['firmwareSHA256'],
              'runnerSHA256': result['runnerSHA256'], 'adapterSHA256': result['adapterSHA256'],
              'timingScriptSHA256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              'timing': timing, 'gateReasons': result['reasons']}
    (output / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({'ok': report['ok'], 'report': str(output / 'summary.json'),
                      'maximumMs': timing.get('maximumMs'), 'draws': timing.get('draws', [])}))
    return 0 if report['ok'] else 1


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except Exception:
        print('FAIL list timing runtime/input error (private details suppressed)')
        raise SystemExit(1)
