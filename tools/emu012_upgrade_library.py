"""Replay build 1166 with a complete saved 10k catalog, then upgrade its copy."""
import json
import re
import struct


def legacy_count(read):
    head = read('page-journal/head').decode().split()
    if len(head) != 3 or not all(re.fullmatch(r'\d+', x) for x in head):
        raise ValueError('legacy-journal-head-invalid')
    total, epoch, flat = map(int, head)
    if epoch > 1 or flat > total or total > 10000:
        raise ValueError('legacy-journal-head-invalid')
    # Retain only the active pointer and ID/complete records. Owner/account and
    # book JSON pass through memory without entering diagnostic output.
    selected = {}
    for i in range(total):
        tail = str(i) if i < flat else f'segments/{i // 4096}/{i // 64 % 64}/{i}'
        data = read(f'page-journal/{"b" if epoch else "a"}/' + tail)
        if len(data) < 8:
            raise ValueError('legacy-journal-segment-invalid')
        magic, count = struct.unpack_from('<II', data)
        if magic != 0x42535031:
            raise ValueError('legacy-journal-segment-invalid')
        offset = 8
        for _ in range(count):
            if len(data) - offset < 8:
                raise ValueError('legacy-journal-segment-invalid')
            keys, size = struct.unpack_from('<II', data, offset)
            offset += 8
            if not 0 < keys <= 4096 or keys > len(data) - offset:
                raise ValueError('legacy-journal-key-invalid')
            key = data[offset:offset + keys].decode()
            offset += keys
            if size == 0xffffffff:
                selected.pop(key, None)
                if key.endswith('/'):
                    for name in list(selected):
                        if name.startswith(key):
                            del selected[name]
            else:
                if size > len(data) - offset:
                    raise ValueError('legacy-journal-value-invalid')
                if key == 'bulk/active' or re.fullmatch(r'bulk/[^/]+/(?:ids|complete)', key):
                    selected[key] = data[offset:offset + size]
                offset += size
        if offset != len(data):
            raise ValueError('legacy-journal-segment-invalid')
    active = selected.get('bulk/active', b'').decode()
    ids = selected.get(f'bulk/{active}/ids', b'')
    if selected.get(f'bulk/{active}/complete') != b'1' or len(ids) % 8:
        raise ValueError('legacy-library-incomplete')
    values = [x[0] for x in struct.iter_unpack('<q', ids)]
    if values and values[0] < 0:
        values.pop(0)
    if not values or values != sorted(set(values)) or values[0] <= 0:
        raise ValueError('legacy-library-ids-invalid')
    return len(values)


def card_count(m, state):
    image = str(state / 'x4pro/sd.img') + '@@1048576'
    def read(path):
        process = m.subprocess.run(['mtype', '-i', image, '::/.crosspoint/orbify-catalog/' + path],
                                   capture_output=True, check=True)
        return process.stdout
    return legacy_count(read)


def run(m, ns, output, states):
    if ns.device != 'x4pro' or ns.synthetic_state is None or ns.fixture_state is None:
        raise ValueError('upgrade-library-requires-owned-pro-fixture')
    state = states / 'upgrade-library'
    port = m.clone_synthetic(ns.synthetic_state, 'x4pro', state)
    if card_count(m, state) != 10020:
        raise ValueError('upgrade-library-10020-required')
    proxy = m.start_test_proxy(False, m.fixture_ports(ns.fixture_state), port)
    try:
        args = m.arguments(state, 'x4pro', output, ns.binary.resolve(), True, ns.timeout)
        args.signed_identity = False
        m.r.provision_emulator_wifi(args)
        m.seed_011_saved_networks(args)
        old = m.BASE / m.OLD_FIRMWARE['x4pro']
        args.partitions = old.with_suffix('.parttable')
        previous = m.drive(args, old, 'upgrade-library-1166', ['wait:15'])
        if not previous['ok'] or card_count(m, state) != 10020:
            return 1
        args.partitions = ns.binary.resolve().parent / 'partitions.bin'
        result = m.drive(args, ns.binary.resolve(), 'upgrade-library', ['wait:5'], True)
        log = (output / 'upgrade-library/firmware.log').read_text()
        result['retainedLoginImported'] = m.signed_in_after_upgrade(log, 'imported')
        result['saved011Books'] = 10020
        if not result['retainedLoginImported']:
            result['reasons'].append('retained-import-not-proven')
        if result['ok'] and not result['reasons']:
            boot = m.r.module(m.ROOT / 'tools/emu012_boot_sync.py', 'emu012_boot_sync')
            result['published012Fixture'] = boot.prepare(m, state)
        result['ok'] = not result['reasons']
        result['negativeControl'] = ns.baseline
        m.write_result(output, 'upgrade-library', result)
        print(json.dumps({k: result.get(k) for k in ('ok', 'reasons', 'saved011Books', 'internalMin', 'internalLargest')}))
        return 0 if result['ok'] and not ns.baseline else 1
    finally:
        proxy.shutdown()
        proxy.server_close()
