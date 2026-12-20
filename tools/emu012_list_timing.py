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
import subprocess
import struct
import time

ROOT = Path(__file__).resolve().parents[1]
TIMING_SHA256 = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
m = None
_state_spec = importlib.util.spec_from_file_location("emu012_state", ROOT / "tools/emu012_state.py")
state_api = importlib.util.module_from_spec(_state_spec)
_state_spec.loader.exec_module(state_api)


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
    # x4pro synthetic pages have numbered placeholders only: one FAST frame
    # (~600 ms emulated) plus query/paint. 1000 fails a gray HALF+planes list
    # frame (~1540 ms), which placeholders alone must never trigger again.
    limit = 1000 if device == 'x4pro' else 4000
    expected = [(3, 0, 0, 5), (3, 0, 5, 5), (3, 0, 0, 5),
                (4, 1, 0, 3), (4, 1, 3, 3), (4, 1, 0, 3),
                (4, 2, 0, 3), (4, 2, 3, 3), (4, 2, 0, 3)]
    if device == 'x3':
        expected = expected[:3]
    reasons = []
    if intervals is not None and (len(intervals) != len(expected) or any(
            row['observationUpperMs'] > limit + 250 for row in intervals)):
        reasons.append('queued-input-or-observation-latency')
    if len(rows) != len(expected):
        reasons.append('list-draw-evidence-incomplete')
    for row, (panel, root, offset, count) in zip(rows, expected):
        if (row['panel'], row['root'], row['offset'], row['rows'], row['state']) != (panel, root, offset, count, 1):
            reasons.append('list-page-or-swipe-regression')
        if row['ms'] > limit:
            reasons.append('list-latency-budget')
    return {'ok': not reasons, 'reasons': sorted(set(reasons)), 'maximumMs': limit, 'draws': rows}


def guest_snapshot(session, name):
    response = session.command('do', 'mark:' + name)
    rows = [json.loads(line) for line in response.splitlines() if line.startswith('{')]
    row = max((row for row in rows if isinstance(row.get('guest_ms'), (int, float))), key=lambda row: row['guest_ms'])
    return {key: row.get(key) for key in ('guest_ms', 'panel_refreshes', 'panel_refresh_ms', 'screen_updates')}


def guest_mark(session, name):
    return guest_snapshot(session, name)['guest_ms']


def deliver_input(session, before, *steps):
    response = session.command('do', *steps)
    rows = [json.loads(line) for line in response.splitlines() if line.startswith('{')]
    delivered = [row for row in rows if row.get('step') in ('touch', 'swipe', 'press')
                 and isinstance(row.get('guest_ms'), (int, float))]
    if not delivered:
        raise ValueError('delivered-input-clock-unavailable')
    # The runner waits for CPU/log quiet BEFORE injecting input. Start at its
    # delivered release, not at our earlier request to the harness. This keeps
    # actual user/input dispatch in the measured interval and excludes only
    # the test runner's pre-injection pacing.
    return dict(before, preInputGuestMs=before['guest_ms'], guest_ms=delivered[-1]['guest_ms'])


def page_counter(text):
    pairs = re.findall(r'([0-9Il|]+)\s*/\s*(\d+)', text)
    return next(((int(a.replace('I', '1').replace('l', '1').replace('|', '1')), int(b))
                 for a, b in reversed(pairs) if int(b) > 10), None)


def local_choice():
    # NativeServiceChoice BSV1, selected=0 (existing local-only service).
    data = bytearray(b'BSV1\1' + b'\0' * 11)
    checksum = 2166136261
    for byte in data[:12]: checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    struct.pack_into('<I', data, 12, checksum)
    return data


def prepare_x3_files(state):
    """Populate only a fresh, validated synthetic SD copy; preserve its account."""
    image = str(state / 'x3' / 'sd.img') + '@@1048576'
    # This profile exposes native On-card lists. Select its existing local-only
    # service in this disposable copy so boot does not import 10,020 synthetic
    # files into the unrelated remote connector before the native index exists.
    # Credentials, NVS and the remote catalog remain intact.
    choice = state / 'native-service.choice'
    choice.write_bytes(local_choice())
    m.quiet(['mcopy', '-o', '-i', image, choice, '::/.booksync/service.choice'])
    for name in ('service.choice.tmp', 'service.choice.bak'):
        subprocess.run(['mdel', '-i', image, '::/.booksync/' + name], capture_output=True)
    listing = m.quiet(['mdir', '-b', '-s', '-i', image, '::/'])
    files = [name for name in listing.splitlines()
             if re.search(r'\.(?:epub|txt|xtc|xtch)$', name, re.I)
             and not any(part.startswith('.') for part in name.replace('::/', '').split('/'))
             and not name.lower().endswith('/booksync/recovery/reports.txt')]
    if len(files) > 10020:
        raise ValueError('synthetic native fixture too large')
    if len(files) == 10020:
        return
    folder = state / 'native-fixture' / 'ListTiming'
    folder.mkdir(parents=True)
    used = {name.rsplit('/', 1)[-1].lower() for name in files}
    n = 0
    for _ in range(10020 - len(files)):
        while ('B%07d.txt' % n).lower() in used: n += 1
        (folder / ('B%07d.txt' % n)).write_text('Synthetic list timing book.\n')
        n += 1
    m.quiet(['mcopy', '-s', '-i', image, folder, '::/'])
    # These are disposable local index artifacts in this copy, never account,
    # remote catalog, NVS or source-snapshot state.
    for name in ('device.index', 'device.index.tmp', 'device.index.bak', 'device.a', 'device.b'):
        subprocess.run(['mdel', '-i', image, '::/.booksync/' + name], capture_output=True)


def native_count(data):
    if len(data) != 48 or data[:4] != b'BSI1' or data[4] > 1 or any(data[5:8]):
        return None
    checksum = 2166136261
    for byte in data[:44]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    count = struct.unpack_from('<I', data, 32)[0]
    if (struct.unpack_from('<I', data, 44)[0] != checksum or count > 100000
            or not struct.unpack_from('<I', data, 8)[0] or not struct.unpack_from('<I', data, 12)[0]
            or struct.unpack_from('<I', data, 36)[0] != 1224 or any(data[40:44])):
        return None
    return count


def wait_native_index(session):
    began = guest_mark(session, 'native-index-wait')
    image = str(session.args.state / 'x3' / 'sd.img') + '@@1048576'
    for _ in range(600):
        # Observe a checked publication; no guest memory or index is changed.
        record = subprocess.run(['mtype', '-i', image, '::/.booksync/device.index'], capture_output=True)
        if record.returncode == 0 and native_count(record.stdout) == 10020:
            session.command('do', 'wait:1')
            return guest_mark(session, 'native-index-ready') - began
        session.command('do', 'wait:1')
    raise ValueError('native-10020-index-not-ready')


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
    if not touch:
        native_wait_ms = wait_native_index(session)
        home_began = guest_mark(session, 'native-home-wait')
        for _ in range(600):
            text, _ = m.capture_text(session, 'native-home-ready')
            if re.search(r'Upgrade from 0\.11|Welcome to BookSync 0\.12', text, re.I):
                session.command('do', 'press:right', 'press:confirm')
            elif re.search(r'A familiar place for your books|Use saved books', text, re.I):
                session.command('do', 'press:confirm')
            elif re.search(r'(?m)^Home\s*$', text):
                break
            if guest_mark(session, 'native-home-probe') - home_began > 600000:
                raise ValueError('native-home-not-ready')
        else:
            raise ValueError('native-home-not-ready')
    m.ensure_home(session, output)
    if touch:
        for _ in range(20):
            text, _ = m.capture_text(session, 'list-library-navigation')
            if re.search(r'(?m)^Library\s*$', text):
                break
            session.command('do', *nav['library_page'])
        else:
            raise ValueError('library-page-unavailable')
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
    prior_images = {}

    def capture(name):
        from PIL import Image
        # A settled CLI shot may wait through a subsequent cover repaint. Read
        # the current QEMU panel directly after its completed-activation count.
        # This script admits only copied synthetic state, never real identities.
        ppm = session.out / 'shots' / (name + '-' + str(time.monotonic_ns()) + '.ppm')
        png = ppm.with_suffix('.png')
        session.command('do', 'hmp:screendump ' + str(ppm) + ' panel')
        with Image.open(ppm) as picture:
            picture.save(png)
        ppm.unlink()
        return m.ocr(png), png

    def ready(name, title, page, root, offset, began, cutoff):
        baseline = getattr(session.args, 'baseline', False)
        seen_refreshes = began['panel_refreshes']
        if not baseline and not isinstance(seen_refreshes, int):
            raise ValueError('panel-completion-proof-unavailable')
        candidate = None
        for _ in range(1200):
            if re.search(r'\[ERR\]\s*\[BSC\] Cannot allocate catalog', session.log()):
                raise ValueError('list-controller-allocation-failed')
            matches = [row for row in draws(session.log())[cutoff:] if row['root'] == root and row['offset'] == offset]
            if matches and matches[-1]['state'] not in (0, 1):
                raise ValueError('list-query-error')
            # The emulator counts only completed panel activations. UART receipt
            # and settled-screen capture may both arrive later; neither is the
            # display completion clock. Retain a conservative guest-clock bound
            # at the new activation, then verify its pixels and fresh draw log.
            snap = guest_snapshot(session, name + '-panel')
            if baseline or snap['panel_refreshes'] > seen_refreshes:
                seen_refreshes = snap['panel_refreshes']
                text, shot = (m.capture_text(session, name + '-probe') if baseline else capture(name + '-probe'))
                after = guest_snapshot(session, name + '-captured')
                observed = snap['guest_ms'] if after['panel_refreshes'] == seen_refreshes else after['guest_ms']
                seen_refreshes = after['panel_refreshes']
                counter = page_counter(text)
                saved_series = root == 2 and re.search(r'Saved view', text, re.I)
                image_hash = hashlib.sha256(shot.read_bytes()).hexdigest()
                changed = offset == 0 or prior_images.get(root) != image_hash
                if re.search(title, text, re.I) and not re.search('Loading saved data', text, re.I) and changed and ((counter and counter[0] == page) or saved_series):
                    candidate = (shot, counter, image_hash, observed, seen_refreshes)
            if candidate and (matches or baseline):
                shot, counter, image_hash, draw_observed, completion_count = candidate
                prior_images[root] = image_hash
                ended = guest_mark(session, name + '-visible')
                session.command('do', 'heap:lists-' + name.lower())
                m.r.shutil.copyfile(shot, output / (name + '.png'))
                intervals.append({'case': name, 'inputGuestMs': began['guest_ms'], 'observedGuestMs': ended,
                                  'drawObservedGuestMs': draw_observed, 'panelCompletionCount': completion_count,
                                  'observationUpperMs': draw_observed - began['guest_ms'],
                                  'harnessRequestGuestMs': began['preInputGuestMs'],
                                  'inputOrigin': 'delivered release; runner pre-injection quiet wait excluded',
                                  'capture': 'raw QEMU panel after completed activation',
                                  'page': page, 'pages': counter[1] if counter else None,
                                  'pageEvidence': 'visible counter' if counter else 'checked draw offset and changed Series screenshot'})
                if matches:
                    selected.append(matches[-1])
                (output / 'list-timing-progress.json').write_text(json.dumps(
                    {'draws': selected, 'screenIntervals': intervals, 'complete': False}, indent=2) + '\n')
                return
            session.command('do', 'wait:0.1')
        raise ValueError('list-page-not-drawn')

    cases = ([(0, 'All books', 0, 5), (1, 'Authors', 6, 3), (2, 'Series', 7, 3)]
             if touch else [(0, 'On.?card|On device', 2, 5)])
    baseline = getattr(session.args, 'baseline', False)
    for root, title, browse_index, row_count in (cases[:1] if baseline else cases):
        case_name = title.replace(' ', '-') if touch else 'On-card'
        if not touch:
            session.command('do', *(['press:right'] * (browse_index - browse_focus)))
            browse_focus = browse_index
        cutoff = len(draws(session.log()))
        began = guest_snapshot(session, 'list-open')
        if touch:
            began = deliver_input(session, began, 'touch:120,140' if root == 0 else 'touch:120,450' if root == 1 else 'touch:350,450')
        else:
            began = deliver_input(session, began, 'press:confirm')
        ready(case_name + '-first', title, 1, root, 0, began, cutoff)
        if not touch:
            session.command('do', *(['press:right'] * (row_count + 1)))
        cutoff = len(draws(session.log()))
        began = guest_snapshot(session, 'list-next')
        began = deliver_input(session, began, *(['touch:90%,97%' if baseline else 'swipe:up:250'] if touch else ['press:confirm']))
        ready(case_name + '-next', title, 2, root, row_count, began, cutoff)
        if baseline:
            break
        if not touch:
            session.command('do', *(['press:right'] * (row_count + 1)))
        cutoff = len(draws(session.log()))
        began = guest_snapshot(session, 'list-previous')
        began = deliver_input(session, began, *(['swipe:down:950'] if touch else ['press:confirm']))
        ready(case_name + '-previous', title, 1, root, 0, began, cutoff)
        session.command('do', *nav['back'])
        if touch: m.screen(session, output, 'list-browse-return', r'All books.*Collections')
    result = qualify(selected, session.args.device, intervals)
    result.update({'mode': 'accurate', 'syntheticOnly': True, 'screenIntervals': intervals,
                   'swipeInput': touch and not baseline, 'baselineOnly': baseline, 'catalogBooks': 10020,
                   'nativeIndexPreparationWaitMs': 0 if touch else native_wait_ms,
                   'entry': 'Home Library card' if touch else 'Home On-card card (physical buttons, local-only source)'})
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
    state_api.add_keep_state(parser)
    ns = parser.parse_args()
    global m
    m = adapter()
    os.umask(0o077)
    stamp = time.strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid())
    output = m.BASE / 'captures/emu012' / ('list-timing-' + stamp)
    with m.run_state.run_state(m.BASE, 'list-timing-' + stamp, keep=ns.keep_state) as owned:
        output.mkdir(parents=True, mode=0o700)
        state = owned / 'state'
        binary = ns.binary.resolve()
        frozen = owned / 'binary'
        frozen.mkdir(parents=True)
        for name in ('firmware.bin', 'firmware.elf', 'firmware.map', 'partitions.bin'):
            shutil.copyfile(binary if name == 'firmware.bin' else binary.parent / name, frozen / name)
        binary = frozen / 'firmware.bin'
        port = m.clone_synthetic(ns.synthetic_state, ns.device, state, allow_x3=ns.device == 'x3')
        if ns.device == 'x3': prepare_x3_files(state)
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
                  'timingScriptSHA256': TIMING_SHA256,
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
