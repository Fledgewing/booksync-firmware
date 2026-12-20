#!/usr/bin/env python3
"""Screen-switch latency on copied synthetic state; complements, never replaces emu012 all.

Each measured step is timed on the guest clock from the delivered input
release (the runner's pre-injection quiet wait is excluded) to:
  firstMs  - the first completed panel activation after the input, and
  settleMs - the last completed activation before the panel stayed quiet.
The emulator counts only completed activations, so both are upper bounds at
the polling resolution (reported as resolutionMs). The method needs no
firmware instrumentation, so the same plan times 0.11 and 0.12 builds.
Firmware `[PERF] Switch` lines, when present, give the per-phase breakdown.

A plan is a JSON list of operations:
  {"op": "do", "steps": [...]}                       untimed setup steps
  {"op": "measure", "name": "home-library", "steps": [...], "expect": "regex"}
  {"op": "home"}                                     return to a settled Home
  {"op": "sync"}                                     start a Full refresh (Settings > Sync)
  {"op": "shot", "name": "x"}                        OCR text into the output
  {"op": "await", "grep": "regex", "maxWaits": 60}   wait (5 s guest steps) for a log line
With --interactive the plan is read one operation at a time from
<output>/ctl/NNNN.json and answered in NNNN.out (diagnostics only).
Only copied synthetic state is accepted; screenshots never show an account.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import time

ROOT = Path(__file__).resolve().parents[1]
spec = __import__('importlib.util').util.spec_from_file_location('switch_clocks', ROOT / 'tools/emu012_list_timing.py')
t = __import__('importlib.util').util.module_from_spec(spec)
spec.loader.exec_module(t)
m = None
SCRIPT_SHA = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
PERF = re.compile(r'\[PERF\] Switch .*$')
SETTLE_MS = 2500
DEADLINE_MS = 60000
FIRST_DEADLINE_MS = 30000


def perf_rows(lines):
    rows = []
    for line in lines:
        match = PERF.search(line)
        if match:
            row = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', match.group(0))}
            screen = re.search(r'screen=(\w+)', match.group(0))
            if screen:
                row['screen'] = screen.group(1)
            rows.append(row)
    return rows


def settle(samples, began_ms, settle_ms=SETTLE_MS):
    """Given (guest_ms, refreshes) samples after input, return the timing.

    A change seen at sample i happened after sample i-1; sample i is the upper
    bound. The panel is settled once no activation completed for settle_ms.
    """
    first = last = None
    resolution = 0
    for index in range(1, len(samples)):
        if samples[index][1] != samples[index - 1][1]:
            gap = samples[index][0] - samples[index - 1][0]
            resolution = max(resolution, gap)
            if first is None:
                first = samples[index][0] - began_ms
            last = samples[index][0] - began_ms
    return dict(firstMs=first, settleMs=last, activations=samples[-1][1] - samples[0][1],
                resolutionMs=resolution)


def quiet_after(samples, began_ms, settle_ms=SETTLE_MS, first_deadline_ms=FIRST_DEADLINE_MS):
    """Settled once settle_ms passed without an activation after the first one.

    A slow screen can take longer than settle_ms to start its first refresh, so
    no activation at all is only accepted as "no response" after
    first_deadline_ms.
    """
    changed = None
    for index in range(1, len(samples)):
        if samples[index][1] != samples[index - 1][1]:
            changed = samples[index][0]
    if changed is None:
        return samples[-1][0] - began_ms >= first_deadline_ms
    return samples[-1][0] - changed >= settle_ms


def measure(session, name, steps, expect=None, settle_ms=SETTLE_MS):
    cutoff = len(session.log().splitlines())
    before = t.guest_snapshot(session, 'switch-before')
    began = t.deliver_input(session, before, *steps)
    samples = [(began['guest_ms'], before['panel_refreshes'])]
    while True:
        snap = t.guest_snapshot(session, 'switch-poll')
        samples.append((snap['guest_ms'], snap['panel_refreshes']))
        if quiet_after(samples, began['guest_ms'], settle_ms):
            break
        if snap['guest_ms'] - began['guest_ms'] > DEADLINE_MS:
            break
    result = dict(name=name, **settle(samples, began['guest_ms'], settle_ms))
    result['perf'] = perf_rows(session.log().splitlines()[cutoff:])
    if expect is not None:
        text, _ = m.capture_text(session, 'switch-' + name)
        result['expected'] = bool(re.search(expect, text, re.I | re.S))
    return result


def go_home(session):
    m.ensure_home(session, session.out)


def start_sync(session):
    return m.request_full_refresh(session)


def run_op(session, output, op, results):
    kind = op['op']
    if kind == 'do':
        return session.command('do', *op['steps'])[-2000:]
    if kind == 'measure':
        row = measure(session, op['name'], op['steps'], op.get('expect'), op.get('settleMs', SETTLE_MS))
        row['phase'] = op.get('phase', 'idle')
        results.append(row)
        (output / 'switch-progress.json').write_text(json.dumps(results, indent=2) + '\n')
        return row
    if kind == 'home':
        go_home(session)
        return 'home'
    if kind == 'sync':
        return start_sync(session)
    if kind == 'shot':
        text, shot = m.capture_text(session, op['name'])
        shutil.copyfile(shot, output / (op['name'] + '.png'))
        return text
    if kind == 'log':
        return '\n'.join(line for line in session.log().splitlines()[-op.get('tail', 4000):]
                         if re.search(op['grep'], line))[-6000:]
    if kind == 'await':
        # Guest-time wait for a log line, e.g. the end of a background sync.
        for _ in range(op.get('maxWaits', 60)):
            if re.search(op['grep'], session.log()):
                return 'seen'
            session.command('do', 'wait:5')
        return 'absent'
    if kind == 'library-page':
        # Synthetic copies keep different Home pager positions: page by OCR.
        go_home(session)
        nav = json.loads((ROOT / 'tools/emu012-data' / (session.args.device + '.json')).read_text())
        for _ in range(20):
            text, _ = m.capture_text(session, 'switch-library-page')
            if re.search(r'(?m)^Library\s*$', text):
                return 'library-page'
            session.command('do', *nav['library_page'])
        return 'error: library-page-unavailable'
    if kind == 'expect':
        # Assert the screen before timing the next step; optionally clear the
        # one-time welcome card that precedes the catalog on fresh copies.
        for _ in range(op.get('tries', 4)):
            text, shot = m.capture_text(session, op['name'])
            if re.search(op['re'], text, re.I | re.S):
                shutil.copyfile(shot, output / (op['name'] + '.png'))
                return 'match'
            if op.get('welcome') and re.search(r'A familiar place for your books|Use saved books', text, re.I):
                session.command('do', *op['welcome'])
                continue
            session.command('do', 'wait:2')
        shutil.copyfile(shot, output / (op['name'] + '.png'))
        return 'error: unexpected screen'
    if kind == 'heap':
        return session.command('do', 'heap:' + op['name'])[-1000:]
    raise ValueError('unknown-op')


def exercise_with(plan, interactive):
    def exercise(session, output, _steps):
        results = []
        if not interactive:
            for op in plan:
                run_op(session, output, op, results)
            return {'switchTiming': results}
        ctl = output / 'ctl'
        ctl.mkdir(exist_ok=True)
        index = 0
        while True:
            path = ctl / ('%04d.json' % index)
            if not path.exists():
                time.sleep(0.2)
                continue
            op = json.loads(path.read_text())
            if op['op'] == 'quit':
                return {'switchTiming': results}
            try:
                answer = run_op(session, output, op, results)
            except Exception as exc:
                answer = 'error: ' + type(exc).__name__ + ' ' + str(exc)
            (ctl / ('%04d.out' % index)).write_text(answer if isinstance(answer, str) else json.dumps(answer, indent=2))
            index += 1
    return exercise


def summarize(results):
    table = {}
    for row in results:
        key = (row['phase'], row['name'])
        table.setdefault(key, []).append(row)
    summary = []
    for (phase, name), rows in table.items():
        settled = [r['settleMs'] for r in rows if r['settleMs'] is not None]
        first = [r['firstMs'] for r in rows if r['firstMs'] is not None]
        summary.append(dict(phase=phase, name=name, runs=len(rows),
                            medianFirstMs=statistics.median(first) if first else None,
                            medianSettleMs=statistics.median(settled) if settled else None,
                            activations=[r['activations'] for r in rows]))
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--device', choices=('x4pro', 'x3'), default='x4pro')
    parser.add_argument('--synthetic-state', type=Path, required=True)
    parser.add_argument('--fixture-state', type=Path)
    parser.add_argument('--plan', type=Path)
    parser.add_argument('--interactive', action='store_true')
    parser.add_argument('--label', default='switch')
    parser.add_argument('--partitions', type=Path, help='partition table for a binary without partitions.bin')
    parser.add_argument('--timeout', type=int, default=14400)
    t.state_api.add_keep_state(parser)
    ns = parser.parse_args()
    global m
    m = t.adapter()
    t.m = m
    os.umask(0o077)
    stamp = ns.label + '-' + time.strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid())
    output = m.BASE / 'captures/emu012' / ('switch-timing-' + stamp)
    with m.run_state.run_state(m.BASE, 'switch-timing-' + stamp, keep=ns.keep_state) as owned:
        output.mkdir(parents=True, mode=0o700)
        state = owned / 'state'
        binary = ns.binary.resolve()
        frozen = owned / 'binary'
        frozen.mkdir(parents=True)
        shutil.copyfile(binary, frozen / 'firmware.bin')
        for name in ('firmware.elf', 'firmware.map'):
            if (binary.parent / name).exists() and binary.name == 'firmware.bin':
                shutil.copyfile(binary.parent / name, frozen / name)
        shutil.copyfile(ns.partitions or binary.parent / 'partitions.bin', frozen / 'partitions.bin')
        binary = frozen / 'firmware.bin'
        port = m.clone_synthetic(ns.synthetic_state, ns.device, state, allow_x3=ns.device == 'x3')
        ports = m.fixture_ports(ns.fixture_state) if ns.fixture_state else None
        proxy = m.start_test_proxy(False, ports, port)
        args = m.arguments(state, ns.device, output, binary, True, ns.timeout)
        args.signed_identity = False
        args.test_port = port
        plan = json.loads(ns.plan.read_text()) if ns.plan else []
        m.tour_or_stress = exercise_with(plan, ns.interactive)
        if not (frozen / 'firmware.elf').exists():
            m.require_matching_elf = lambda binary: None
        try:
            result = m.drive(args, binary, 'switch', ['tour'])
        finally:
            proxy.shutdown()
            proxy.server_close()
        rows = result.get('evidence', {}).get('switchTiming', [])
        report = {'ok': result['ok'], 'binarySHA256': result['firmwareSHA256'], 'timingScriptSHA256': SCRIPT_SHA,
                  'summary': summarize(rows), 'rows': rows, 'gateReasons': result['reasons'],
                  'internalMin': result.get('internalMin'), 'internalLargest': result.get('internalLargest')}
        (output / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps({'ok': report['ok'], 'report': str(output / 'summary.json'), 'summary': report['summary']}, indent=1))
        return 0 if report['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
