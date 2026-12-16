"""Early HTTP allocation under delayed tailnet bootstrap; signed copies only."""
import json
from pathlib import Path
import re


def addresses(m, binary):
    m.require_matching_elf(binary)
    nm = Path.home() / '.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm'
    symbols = m.quiet([nm, '-C', binary.with_suffix('.elf')])
    out = []
    for symbol in ('hal_transfer_metrics::calls', '(anonymous namespace)::s_tunnel_ready'):
        matches = [int(row.split()[0], 16) for row in symbols.splitlines()
                   if row.endswith(' ' + symbol) and row.split()[1] in 'bBdDVu']
        if len(matches) != 1:
            raise ValueError('tailnet-probe-symbol-unavailable')
        out.append(matches[0])
    return out[0] + 7 * 8, out[1]  # HTTP counter only; no account/packet memory.


def observe(m, session, binary):
    http, ready = addresses(m, binary)
    monitor = m.r.QMP(session.directory / 'fault.sock')
    samples = []
    released = False
    wrong = False
    try:
        if monitor.call('qom-get', path='/objects/boot-delay', property='interval') != 3000000:
            raise ValueError('tailnet-delay-not-proven')
        for _ in range(120):  # Existing 30-second connection window, no larger timeout.
            if re.search(r'\[SYNC\] result=5 catalog=0', session.log()):
                raise ValueError('tailnet-wifi-not-joined')
            response = session.command('do', 'wait:0.25', 'hmp:xp /2uw ' + hex(http),
                                       'hmp:xp /1ub ' + hex(ready))
            rows = [json.loads(x) for x in response.splitlines() if x.startswith('{')]
            rows = [x for x in rows if x.get('step') == 'hmp']
            if len(rows) != 2:
                raise ValueError('tailnet-probe-missing')
            count = m.monitor_words(rows[0])
            flag = m.monitor_words(rows[1])
            if len(count) != 2 or len(flag) != 1 or flag[0] not in (0, 1):
                raise ValueError('tailnet-probe-invalid')
            guest = rows[0]['guest_ms']
            calls = count[0] + (count[1] << 32)
            samples.append({'guestMs': guest, 'httpCalls': calls, 'tunnelReady': bool(flag[0])})
            wrong |= bool(calls and not flag[0])
            if guest - samples[0]['guestMs'] > 30000:
                break
            # Delay every link exchange during startup, then flush the owned
            # QEMU filter. Guest virtual time drives it, never host wall time.
            receipt = session.directory / 'fault-receipt.json'
            activated = json.loads(receipt.read_text())['activatedGuestNs'] / 1000000 if receipt.exists() else None
            if activated is not None and guest - activated >= 3000 and not released:
                monitor.call('qom-set', path='/objects/boot-delay', property='status', value='off')
                released = True
            if released and calls and flag[0]:
                # Boot can include USB sleep before the working owners exist.
                # Sample the live request, not only that earlier heap history.
                session.command('do', 'heap:tailnet-ready')
                break
        result = {'delayIntervalGuestUs': 3000000, 'released': released, 'samples': samples,
                  'httpBeforeTunnel': wrong, 'firstHttpAfterTunnel': bool(samples and samples[-1]['httpCalls'] and samples[-1]['tunnelReady'])}
        (session.args.reports / 'boot-tailnet' / 'readiness.json').write_text(json.dumps(result, indent=2) + '\n')
        if wrong:
            raise ValueError('http-before-tailnet-ready')
        if not released or not result['firstHttpAfterTunnel'] or not any(not x['tunnelReady'] for x in samples):
            raise ValueError('tailnet-delay-not-proven')
        return result
    finally:
        monitor.close()


def run(m, ns, output, states):
    if ns.device != 'x4pro':
        raise ValueError('tailnet-regression-requires-pro')
    source = m.signed_snapshot('x4pro')
    if ns.signed_state is not None:
        source = ns.signed_state.resolve()
        if source.name != 'x4pro' or not source.is_relative_to(m.BASE / 'emu-runs'):
            raise ValueError('tailnet-signed-copy-required')
    before = {name: m.hashlib.file_digest((source / name).open('rb'), 'sha256').hexdigest()
              for name in ('flash.bin', 'sd.img')}
    m.host_diag.wait_signed_identity(m.BASE)
    m.clone(source, states / 'x4pro')
    proof = None
    if ns.signed_state is not None:
        boot = m.r.module(m.ROOT / 'tools/emu012_boot_sync.py', 'emu012_boot_sync')
        proof = boot.prepare(m, states)
    args = m.arguments(states, 'x4pro', output, ns.binary.resolve(), False, ns.timeout)
    args.signed_identity = True
    m.r.provision_emulator_wifi(args)
    args.slow_tailnet = True
    args.boot_sync_mode = 'tailnet'
    lease = m.host_diag.acquire_identity(m.r, args, m.BASE)
    try:
        result = m.drive(args, ns.binary.resolve(), 'boot-tailnet', ['boot-tailnet'])
    finally:
        lease.close()
    unchanged = all(m.hashlib.file_digest((source / name).open('rb'), 'sha256').hexdigest() == value
                    for name, value in before.items())
    result['signedInSnapshotUnchanged'] = unchanged
    result['checkpointFixture'] = proof
    result['negativeControl'] = ns.baseline
    m.write_result(output, 'boot-tailnet', result)
    print(json.dumps({'scenario': 'boot-tailnet', 'ok': result['ok'], 'baseline': ns.baseline,
                      'reasons': result['reasons'], 'snapshotUnchanged': unchanged}))
    return 0 if result['ok'] and unchanged and not ns.baseline else 1
