"""Port only a copied NVS public routing cache to the existing C3 capacity.

No files, credentials, server calls or authentication APIs are accessed here.
Shrink existing cache entries in place so NVS keeps its erased-page reserve.
"""
import struct
import zlib


def crc(data):
    return zlib.crc32(data, 0xffffffff) & 0xffffffff


def require(ok):
    if not ok:
        raise ValueError('copied routing cache is malformed or cannot be compacted in place')


def compact_peer_cache(image, capacity=3):
    original = bytes(image)
    require(len(original) >= 4096 and len(original) % 4096 == 0 and 1 <= capacity <= 64)
    entries = []
    for off in range(0, len(original), 4096):
        page = original[off:off + 4096]
        if page == b'\xff' * 4096:
            continue
        require(struct.unpack_from('<I', page, 28)[0] == crc(page[4:28]))
        sequence = struct.unpack_from('<I', page, 4)[0]
        slot = 0
        while slot < 126:
            if (page[32 + slot // 4] >> ((slot % 4) * 2)) & 3 != 2:
                slot += 1
                continue
            raw = page[64 + slot * 32:96 + slot * 32]
            span = raw[2]
            if not span or span > 126 - slot or struct.unpack_from('<I', raw, 4)[0] != crc(raw[:4] + raw[8:]):
                slot += 1
                continue
            entries.append((sequence, off, slot, raw, page[96 + slot * 32:64 + (slot + span) * 32]))
            slot += span
    entries.sort(key=lambda e: e[:3])
    namespaces = [e for e in entries if e[3][0:2] == bytes((0, 1)) and e[3][8:24].split(b'\0')[0] == b'ml_peers']
    proof = dict(cachePresent=bool(namespaces), changed=False, nonRoutingBytesUnchanged=True,
                 erasedPagesUnchanged=True, authKeyFileAccess=False)
    if not namespaces:
        return original, proof
    namespace = namespaces[-1][3][24]
    peers = [e for e in entries if e[3][0] == namespace and e[3][8:24].split(b'\0')[0] == b'tbl']
    if not peers:
        return original, proof

    def payload(entry):
        _, off, slot, raw, data = entry
        for s in range(slot, slot + raw[2]):
            require((original[off + 32 + s // 4] >> ((s % 4) * 2)) & 3 == 2)
        length = struct.unpack_from('<H', raw, 24)[0]
        require(length <= len(data))
        data = data[:length]
        require(crc(data) == struct.unpack_from('<I', raw, 28)[0])
        return data

    indices = [e for e in peers if e[3][1] == 0x48]
    index = indices[-1] if indices else None
    if index:
        expected, chunks, first = struct.unpack_from('<IBB', index[3], 24)
        require(first in (0, 128) and 1 <= chunks <= 128 and first + chunks <= 256)
        parts = []
        for chunk in range(first, first + chunks):
            candidates = [e for e in peers if e[3][1] == 0x42 and e[3][3] == chunk]
            require(bool(candidates))
            parts.append(candidates[-1])
        blob = b''.join(payload(e) for e in parts)
        require(len(blob) == expected)
    else:
        candidates = [e for e in peers if e[3][1] == 0x41]
        require(bool(candidates))
        parts = [candidates[-1]]
        blob = payload(parts[0])
        first = parts[0][3][3]
    require(len(blob) >= 4)
    count, clock = struct.unpack_from('<HH', blob)
    require(count <= 64 and len(blob) >= 4 + 92 * count)
    kept = min(count, capacity)
    proof.update(originalPeers=count, c3Peers=kept, originalBytes=len(blob), c3Bytes=4 + 92 * kept)
    if len(blob) <= 4 + 92 * capacity and count <= capacity:
        return original, proof
    records = [blob[4 + 92 * i:4 + 92 * (i + 1)] for i in range(count)]
    # Match Tailnet::serverIp(): cached startup needs this specific peer,
    # regardless of another peer's more recent discovery/LRU update.
    tailnet = [e for e in entries if e[3][0:2] == bytes((0, 1)) and e[3][8:24].split(b'\0')[0] == b'tailnet']
    priority = 0
    if tailnet:
        ns = tailnet[-1][3][24]
        for key in (b'srv_ip', b'pin_ip'):
            values = [e for e in entries if e[3][0:2] == bytes((ns, 4)) and e[3][8:24].split(b'\0')[0] == key]
            if values:
                priority = struct.unpack_from('<I', values[-1][3], 24)[0]
            if priority:
                break
    recent = sorted(records, key=lambda e: struct.unpack_from('<H', e, 90)[0], reverse=True)[:kept]
    proof['priorityNeededExplicitPreservation'] = bool(priority) and any(
        struct.unpack_from('<I', e)[0] == priority for e in records) and not any(
            struct.unpack_from('<I', e)[0] == priority for e in recent)
    records.sort(key=lambda e: (bool(priority) and struct.unpack_from('<I', e)[0] == priority,
                                struct.unpack_from('<H', e, 90)[0]), reverse=True)
    proof['priorityPeerPresent'] = bool(priority) and any(struct.unpack_from('<I', e)[0] == priority for e in records)
    proof['priorityPeerPreserved'] = not proof['priorityPeerPresent'] or any(
        struct.unpack_from('<I', e)[0] == priority for e in records[:kept])
    compact = struct.pack('<HH', kept, clock) + b''.join(records[:kept])
    targets = [e for e in parts if (e[3][2] - 1) * 32 >= len(compact)]
    require(bool(targets))
    target = targets[0]
    updated = bytearray(original)
    allowed = set()

    def erase(entry, start=0):
        _, off, slot, raw, _ = entry
        for s in range(slot + start, slot + raw[2]):
            at = off + 32 + s // 4
            updated[at] &= ~(3 << ((s % 4) * 2))
            allowed.add(at)

    # Retire obsolete public cache chunks, never entries in other namespaces.
    for entry in peers:
        if entry != target and entry != index:
            erase(entry)
    _, off, slot, raw, _ = target
    span = 1 + (len(compact) + 31) // 32
    header = bytearray(raw)
    header[2], header[3] = span, first
    struct.pack_into('<H', header, 24, len(compact))
    struct.pack_into('<I', header, 28, crc(compact))
    struct.pack_into('<I', header, 4, crc(header[:4] + header[8:]))
    at = off + 64 + slot * 32
    updated[at:at + 32] = header
    updated[at + 32:at + 32 + len(compact)] = compact
    allowed.update(range(at, at + 32 + len(compact)))
    erase(target, span)
    if index:
        _, off, slot, raw, _ = index
        header = bytearray(raw)
        struct.pack_into('<IBB', header, 24, len(compact), 1, first)
        struct.pack_into('<I', header, 4, crc(header[:4] + header[8:]))
        at = off + 64 + slot * 32
        updated[at:at + 32] = header
        allowed.update(range(at, at + 32))
    require(all(a == b or i in allowed for i, (a, b) in enumerate(zip(original, updated))))
    require(all(original[i:i + 4096] != b'\xff' * 4096 or updated[i:i + 4096] == original[i:i + 4096]
                for i in range(0, len(original), 4096)))
    proof['changed'] = True
    return bytes(updated), proof
