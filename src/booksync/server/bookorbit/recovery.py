#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only bounded recovery inspection for copied private native records.

The CLI prints format/size metadata only, never scope, path or reading content.
It creates no files and performs no repair, migration, acknowledgement or network.
"""
import json
import math
from pathlib import Path
import struct
import sys

MAX_BYTES = 32 * 1024


def require(condition):
    if not condition:
        raise ValueError('invalid or unsupported record')


def number(data, at, count):
    require(at + count <= len(data))
    return int.from_bytes(data[at:at + count], 'little')


def checksum(data, value=2166136261):
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def text(value, maximum, required=False):
    require((not required or bool(value)) and len(value) <= maximum and b'\0' not in value)


def identity(value):
    require(len(value) == 64 and any(value[:16]) and any(value[16:32]) and any(value[32:]))


class Cursor:
    def __init__(self, data, at):
        self.data, self.at = data, at

    def take(self, size):
        require(size <= len(self.data) - self.at)
        value = self.data[self.at:self.at + size]
        self.at += size
        return value

    def number(self, size):
        return int.from_bytes(self.take(size), 'little')

    def string(self):
        return self.take(self.number(2))

    def end(self):
        require(self.at == len(self.data))


def bound_open(payload, scope, source):
    require(len(payload) >= 80 and payload[:4] in (b'BSO2', b'BSO3') and number(payload, 4, 2) != 0)
    lengths = [number(payload, at, 2) for at in (6, 8, 10, 12)]
    require(number(payload, 14, 2) == 0)
    require(all(0 < size <= maximum for size, maximum in zip(lengths, (1024, 128, 128, 1152))))
    identity(payload[16:80])
    require(payload[16:80] == source)
    cursor = Cursor(payload, 80)
    path, server, account, proof = [cursor.take(size) for size in lengths]
    cursor.end()
    text(path, 1024, True)
    text(server, 128, True)
    text(account, 128, True)
    require((server, account) == scope and bool(proof))


def position(flags, fraction, at, kind, version, raw, label, mask):
    require(not flags & ~mask and math.isfinite(fraction) and 0 <= fraction <= 1)
    require(bool(flags & 2) or fraction == 0)
    require(not flags & 4 or (flags & 2 and fraction == 0))
    require(len(raw) <= 4096)
    text(label, 100)
    if not flags & 1:
        require(not flags and fraction == 0 and at == 0 and kind == 0 and version == 0 and not raw and not label)


def state(flags, rating, status, modified, review, history):
    require(not flags & ~15 and rating <= 5)
    text(status, 32)
    require(not flags & 1 or bool(status))
    text(modified, 10 if history else 64)
    text(review, 10000)
    require(flags & 8 or not review)
    require(not flags & 8 or flags & 4)


def inspect_record(data):
    require(16 <= len(data) <= MAX_BYTES)
    tag = data[:4]
    require(tag in (b'BPG1', b'BNS1', b'BPS1', b'BPS2', b'BAR1') and number(data, 4, 4) == len(data))
    start = 16 if tag in (b'BPS1', b'BPS2') else 12
    require(number(data, 8, 4) == checksum(data[start:]))
    result = {'format': tag.decode('ascii'), 'bytes': len(data), 'valid': True}
    if tag == b'BAR1':
        require(len(data) >= 80)
        require(number(data, 12, 8) < 1 << 63 and number(data, 20, 8) < 1 << 63)
        require(data[34] <= 2 and not data[35] & ~1 and data[76] <= 2)
        require(not data[77] & ~3 and (not data[77] & 2 or data[77] & 1))
        require(data[78:80] == bytes(2))
        cursor = Cursor(data, 80)
        for index, maximum in enumerate((19, 19, 4000, 4000, 32, 32, 32, 10000, 5000, 500, 500, 32)):
            length = number(data, 52 + 2 * index, 2)
            require(length <= maximum)
            cursor.take(length)  # Raw bytes may contain unknown locator data.
        cursor.end()
        result.update(payload_bytes=len(data) - 80)
    elif tag == b'BPG1':
        require(len(data) <= 8192 and len(data) >= 126)
        flags = number(data, 12, 2)
        require(not flags & ~127 and (not flags & 32 or flags & 1))
        require(number(data, 28, 8) and number(data, 36, 8))
        source = data[60:124]
        identity(source)
        cursor = Cursor(data, 126)
        server, account, payload, raw, label, document = [cursor.take(number(data, at, 2)) for at in (18, 20, 22, 24, 26, 124)]
        cursor.end()
        text(server, 128, True)
        text(account, 128, True)
        text(document, 128, True)
        require(len(payload) <= 2512)
        bound_open(payload, (server, account), source)
        fraction = struct.unpack_from('<d', data, 52)[0]
        at = number(data, 44, 8)
        native_flags = (flags >> 1) & 15 | (16 if flags & 64 else 0)
        position(native_flags, fraction, at, number(data, 14, 2), number(data, 16, 2), raw, label, 31)
        require(not flags & 1 or (flags & 2 and flags & 4 and at and raw))
        result.update(capture=True, deliver=bool(flags & 1), raw_bytes=len(raw))
    elif tag == b'BNS1':
        require(len(data) <= 24 * 1024)
        require(len(data) >= 130 and not number(data, 12, 2) & ~3 and number(data, 14, 2) == 0)
        require(number(data, 16, 8) != 0)
        source = data[40:104]
        identity(source)
        cursor = Cursor(data, 130)
        parts = [cursor.take(number(data, at, 2)) for at in range(104, 124, 2)]
        parts.append(cursor.take(number(data, 128, 2)))
        cursor.end()
        server, account, payload, status, modified, review, review_modified, known_status, known_modified, known_review, document = parts
        text(server, 128, True)
        text(account, 128, True)
        text(review_modified, 64)
        state(data[124], data[125], status, modified, review, False)
        state(data[126], data[127], known_status, known_modified, known_review, True)
        entry, opened = number(data, 24, 8), number(data, 32, 8)
        require(bool(number(data, 12, 2) & 2) == bool(entry))
        if entry:
            text(document, 128, True)
            require(opened and len(payload) <= 2512)
            bound_open(payload, (server, account), source)
        else:
            require(not opened and not payload and not document)
        result.update(capture=bool(entry), review_bytes=len(review), known_review_bytes=len(known_review))
    else:
        require(len(data) <= 16384 and number(data, 12, 4) == 0)
        cursor = Cursor(data, 16)
        text(cursor.string(), 128, True)
        text(cursor.string(), 128, True)
        identity(cursor.take(64))
        token = cursor.number(8)
        cursor.take(24)
        policy = cursor.number(1)
        require(not policy & ~63)
        present = []
        sizes = []
        for _ in range(3):
            flags = cursor.number(1)
            fraction = struct.unpack('<d', cursor.take(8))[0]
            at, kind, version = cursor.number(8), cursor.number(2), cursor.number(2)
            raw, label = cursor.string(), cursor.string()
            position(flags, fraction, at, kind, version, raw, label, 31 if tag == b'BPS2' else 15)
            present.append(bool(flags & 1))
            sizes.append(len(raw))
        cursor.end()
        require(not policy & 4 or (present[0] and token))
        require(not policy & 2 or present[0])
        result.update(capture=False, raw_bytes=sizes)
    return result


def inspect_native_storage(stream, prefix):
    if prefix == b'BUI1':
        data = prefix + stream.read(357)
        require(104 <= len(data) <= 360 and not any(data[13:16]) and data[12] <= 1)
        require(number(data, 4, 8) and any(data[16:32]))
        identity(data[32:96])
        server, account = number(data, 96, 2), number(data, 98, 2)
        require(len(data) == 104 + server + account)
        text(data[104:104 + server], 128, True)
        text(data[104 + server:], 128, True)
        require(number(data, 100, 4) == checksum(data[104:], checksum(data[:100])))
        return {'format': 'BUI1', 'bytes': len(data), 'valid': True}
    replica = prefix in (b'BNR1', b'BNR2')
    size = 184 if replica else 176
    header = prefix + stream.read(size - 4)
    require(len(header) == size)
    total, wanted = number(header, 4, 4), number(header, 8, 4)
    require(0 < number(header, 16 if replica else 20, 8) < (1 << 64) - 1)
    require(header[13] <= 1)
    identity(header[40:104] if replica else header[28:92])
    if replica:
        require(header[12] <= (4 if prefix == b'BNR2' else 2) and not any(header[14:16]) and not any(header[182:184]))
        require(any(header[24:40]))
        old, new = number(header, 174, 4), number(header, 178, 4)
        require((not old or 80 <= old <= MAX_BYTES) and 80 <= new <= MAX_BYTES)
        if not header[12]:
            require(not old and not any(header[104:168]))
        lengths = [number(header, at, 2) for at in (168, 170, 172)]
    else:
        require(not header[12] & ~7 and not any(header[172:176]))
        require(not header[12] & 5 or any(header[156:172]))
        require(header[12] & 1 or header[92:124] == header[124:156])
        lengths = [number(header, at, 2) for at in (14, 16, 18)]
    value, consumed = checksum(header[12:]), size
    def take(count):
        nonlocal value, consumed
        data = stream.read(count)
        require(len(data) == count)
        consumed += count
        value = checksum(data, value)
        return data
    for length in lengths:
        require(0 < length <= 128)
        text(take(length), 128, True)
    if replica:
        for length, latest in ((old, False), (new, True)):
            if not length:
                continue
            data = take(length)
            inspect_record(data)
            require(data[:4] == b'BAR1' and data[36:52] == header[24:40] and not data[77])
            require(data[76] in (1, 2))
            if latest:
                require(data[76] == (1 if not header[12] else 2) or header[12] == 4)
                require(header[12] in (0, 4) or number(data, 12, 8))
                require(header[12] in (0, 3, 4) or any(header[136:168]) or data[34] == 2)
    require(consumed == total and value == wanted and not stream.read(1))
    return {'format': prefix.decode('ascii'), 'bytes': total, 'valid': True}


def inspect_annotation_index(stream, prefix):
    header = prefix + stream.read(88)
    require(len(header) == 92 and header[12] <= 1 and not any(header[13:16]) and not any(header[90:92]))
    identity(header[20:84])
    count = number(header, 16, 4)
    require(0 < count <= 2048)
    total, wanted = number(header, 4, 4), number(header, 8, 4)
    lengths = [number(header, at, 2) for at in (84, 86, 88)]
    require(all(0 < n <= 128 for n in lengths) and total == 92 + sum(lengths) + 16 * count)
    value = checksum(header[12:])
    for length in lengths:
        data = stream.read(length)
        require(len(data) == length)
        text(data, 128, True)
        value = checksum(data, value)
    previous = bytes(16)
    for _ in range(count):
        data = stream.read(16)
        require(len(data) == 16 and previous < data)
        value = checksum(data, value)
        previous = data
    require(value == wanted and not stream.read(1))
    return {'format': 'BNI1', 'bytes': total, 'valid': True}


def inspect_runtime(stream, prefix):
    """Inspection exposes only structure; scope tokens and native data stay private."""
    if prefix == b'BNA1':
        header = prefix + stream.read(20)
        require(len(header) == 24 and header[4:8] == b'\1\0\0\0' and not number(header, 20, 4))
        count, highest = number(header, 8, 4), number(header, 12, 8)
        require(count <= 100000 and bool(count) == bool(highest))
        digest, previous = checksum(header), 0
        for _ in range(count):
            entry = stream.read(8)
            require(len(entry) == 8)
            current = number(entry, 0, 8)
            require(current > previous)
            previous, digest = current, checksum(entry, digest)
        tail = stream.read(4)
        require(previous == highest and len(tail) == 4 and number(tail, 0, 4) == digest and not stream.read(1))
        return {'format': 'BNA1', 'valid': True, 'generations': count}
    data = prefix + stream.read(4097)
    require(len(data) <= 4096 and not stream.read(1))
    if prefix == b'BSC3':
        require(len(data) == 76 and data[4:8] == b'\1\0\0\0')
        require(any(data[8:40]) and any(data[40:56]) and any(data[56:72]) and data[40:56] != data[56:72])
        require(number(data, 72, 4) == checksum(data[:72]))
    elif prefix == b'BSV1':
        require(len(data) == 16 and data[4:8] == b'\1\0\0\0' and data[10:12] == bytes(2))
        require(number(data, 12, 4) == checksum(data[:12]))
    elif prefix == b'BCK1':
        require(len(data) >= 24 and data[4:8] == b'\1\0\0\0')
        sizes = [number(data, offset, 2) for offset in (16, 18)]
        require(all(0 < size <= 128 for size in sizes) and len(data) == 24 + sum(sizes))
        require(946684800 <= number(data, 8, 8) <= 4165516800)
        text(data[24:24 + sizes[0]], 128, True)
        text(data[24 + sizes[0]:], 128, True)
        require(number(data, 20, 4) == checksum(data[24:], checksum(data[:20])))
    elif prefix == b'BPC1':
        require(12 <= len(data) <= 2524 and number(data, 4, 4) == len(data) - 12)
        require(number(data, 8, 4) == checksum(data[12:]))
        payload = data[12:]
        require(len(payload) >= 80)
        lengths = [number(payload, offset, 2) for offset in (6, 8, 10, 12)]
        server_at = 80 + lengths[0]
        scope = (payload[server_at:server_at + lengths[1]],
                 payload[server_at + lengths[1]:server_at + lengths[1] + lengths[2]])
        bound_open(payload, scope, payload[16:80])
    elif prefix == b'BPD1':
        require(len(data) == 161 and number(data, 4, 8) and number(data, 12, 8) and data[20] <= 1)
        sample = data[21:]
        require(sample[:4] == b'BSC2' and sample[4] == 1 and sample[5] <= 1 and sample[6] <= 1 and not sample[7])
        require(sample[92] <= 20 and sample[93] <= 20 and number(sample, 132, 8) == number(data, 12, 8))
        require(number(sample, 116, 4) <= number(sample, 120, 4) <= 50001)
    else:
        require(False)
    return {'format': prefix.decode('ascii'), 'bytes': len(data), 'valid': True}


def inspect_stream(stream):
    """Bounded inspection: at most one BAR1 record, never an entire push-down."""
    prefix = stream.read(4)
    if prefix in (b'BNA1', b'BSC3', b'BSV1', b'BCK1', b'BPC1', b'BPD1'):
        return inspect_runtime(stream, prefix)
    if prefix == b'BNI1':
        return inspect_annotation_index(stream, prefix)
    if prefix in (b'BUI1', b'BNR1', b'BNR2', b'BNL1'):
        return inspect_native_storage(stream, prefix)
    if prefix not in (b'BAF1', b'BAP1'):
        return inspect_record(prefix + stream.read(MAX_BYTES - 3))
    header = prefix + stream.read(132)
    require(len(header) == 136)
    total, wanted = number(header, 4, 4), number(header, 8, 4)
    flags, kind = number(header, 12, 2), header[14]
    require(not flags & ~127 and kind <= 1 and header[15] == 0)
    require(number(header, 16, 8) and number(header, 24, 8))
    source = header[56:120]
    identity(source)
    cursor, next_cursor = number(header, 40, 4), number(header, 44, 4)
    rows, keys = number(header, 48, 4), number(header, 52, 4)
    pending = prefix == b'BAP1'
    require(rows <= (600 if pending else 1024) and keys <= 1024 and (not pending or not keys))
    require(cursor <= next_cursor <= cursor + 16)
    value, consumed = checksum(header[12:]), 136
    def take(size):
        nonlocal value, consumed
        data = stream.read(size)
        require(len(data) == size)
        consumed += size
        value = checksum(data, value)
        return data
    lengths = [number(header, at, 2) for at in (120, 122, 124, 126)]
    require(all(0 < n <= cap for n, cap in zip(lengths, (128, 128, 2512, 128))))
    server, account, payload, document = [take(n) for n in lengths]
    text(server, 128, True)
    text(account, 128, True)
    text(document, 128, True)
    bound_open(payload, (server, account), source)
    for _ in range(rows):
        row_header = take(80)
        size = number(row_header, 4, 4)
        require(80 <= size <= MAX_BYTES)
        inspect_record(row_header + take(size - 80))
    for _ in range(keys):
        key = take(51)
        require(all(c in b'0123456789abcdef' for c in key[:32]))
        text(key[32:], 19, True)
    require(consumed == total and value == wanted and not stream.read(1))
    return {'format': prefix.decode('ascii'), 'bytes': total, 'valid': True,
            'rows': rows, 'keys': keys, 'pending': pending}


def main():
    if len(sys.argv) != 2:
        print('Usage: recovery.py <copied native record>', file=sys.stderr)
        return 2
    try:
        with Path(sys.argv[1]).open('rb') as stream:
            result = inspect_stream(stream)
        print(json.dumps(result, sort_keys=True))
        return 0
    except (OSError, ValueError, struct.error):
        print('Native record unavailable, damaged or unsupported', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
