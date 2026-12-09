import importlib.util
from pathlib import Path
import struct
import unittest
import zlib

spec = importlib.util.spec_from_file_location('peer_cache', Path(__file__).resolve().parents[1] / 'emu012_peer_cache.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


def crc(data):
    return zlib.crc32(data, 0xffffffff) & 0xffffffff


def entry(ns, kind, span, chunk, key, payload):
    raw = bytearray(b'\xff' * 32)
    raw[:4] = bytes((ns, kind, span, chunk))
    raw[8:24] = key.ljust(16, b'\0')
    raw[24:32] = payload
    struct.pack_into('<I', raw, 4, crc(raw[:4] + raw[8:]))
    return bytes(raw)


def page(sequence, body):
    result = bytearray(b'\xff' * 4096)
    struct.pack_into('<II', result, 0, 0xfffffffe, sequence)
    result[8] = 0xfe
    struct.pack_into('<I', result, 28, crc(result[4:28]))
    result[64:64 + len(body)] = body
    for i in range(len(body) // 32):
        result[32 + i // 4] &= ~(1 << ((i % 4) * 2))
    return bytes(result)


def fixture(count=8, split=False, padded=False, cache=True, declared=None, legacy=False, priority=None, pin=None):
    # Public deterministic test values, including an unrelated identity entry.
    base = entry(0, 1, 1, 255, b'identity', bytes((1,)) + b'\xff' * 7)
    base += entry(1, 1, 1, 255, b'sentinel', bytes((37,)) + b'\xff' * 7)
    if not cache:
        return page(0, base) + b'\xff' * 8192
    base += entry(0, 1, 1, 255, b'ml_peers', bytes((2,)) + b'\xff' * 7)
    if priority is not None or pin is not None:
        base += entry(0, 1, 1, 255, b'tailnet', bytes((3,)) + b'\xff' * 7)
        for key, value in ((b'srv_ip', priority), (b'pin_ip', pin)):
            if value is not None:
                base += entry(3, 4, 1, 255, key, struct.pack('<I', value) + b'\xff' * 4)
    records = []
    for i in range(count):
        record = bytearray(92)
        struct.pack_into('<I', record, 0, i + 1)
        record[4:36] = bytes((i,)) * 32
        struct.pack_into('<H', record, 90, i + 1)
        records.append(bytes(record))
    blob = struct.pack('<HH', count if declared is None else declared, count) + b''.join(records)
    if padded:
        blob = blob.ljust(740, b'\0')
    parts = (blob[:128], blob[128:]) if split else (blob,)
    bodies = [base] + ([b''] if split else [])
    for i, part in enumerate(parts):
        head = entry(2, 0x41 if legacy else 0x42, 1 + (len(part) + 31) // 32, 255 if legacy else i,
                     b'tbl', struct.pack('<HHI', len(part), 65535, crc(part)))
        bodies[i] += head + part.ljust((len(part) + 31) // 32 * 32, b'\xff')
    if not legacy:
        bodies[-1] += entry(2, 0x48, 1, 255, b'tbl', struct.pack('<IBBH', len(blob), len(parts), 0, 65535))
    return b''.join(page(i, body) for i, body in enumerate(bodies)).ljust(12288, b'\xff')


def public_blob(image):
    # Independent reader follows only live public blob chunks and their index.
    chunks, index, legacy = {}, None, None
    for off in range(0, len(image), 4096):
        for slot in range(126):
            if (image[off + 32 + slot // 4] >> ((slot % 4) * 2)) & 3 != 2:
                continue
            at = off + 64 + slot * 32
            raw = image[at:at + 32]
            if raw[0] != 2 or raw[8:24].split(b'\0')[0] != b'tbl':
                continue
            assert crc(raw[:4] + raw[8:]) == struct.unpack_from('<I', raw, 4)[0]
            if raw[1] == 0x48:
                index = struct.unpack_from('<IBB', raw, 24)
            elif raw[1] in (0x41, 0x42):
                size = struct.unpack_from('<H', raw, 24)[0]
                data = image[at + 32:at + 32 + size]
                assert crc(data) == struct.unpack_from('<I', raw, 28)[0]
                if raw[1] == 0x41:
                    legacy = data
                else:
                    chunks[raw[3]] = data
    if index:
        size, count, first = index
        data = b''.join(chunks[i] for i in range(first, first + count))
        assert len(data) == size
        return data
    return legacy


class PortablePeerCacheTest(unittest.TestCase):
    def test_cached_start_server_is_kept_even_when_its_lru_is_old(self):
        for priority, pin, selected in ((1, None, 1), (0, 2, 2), (2, 1, 2)):
            original = fixture(priority=priority, pin=pin)
            after, proof = m.compact_peer_cache(original)
            self.assertTrue(proof['priorityPeerPresent'])
            self.assertTrue(proof['priorityPeerPreserved'])
            self.assertTrue(proof['priorityNeededExplicitPreservation'])
            blob = public_blob(after)
            self.assertEqual([struct.unpack_from('<I', blob, 4 + 92 * i)[0] for i in range(3)], [selected, 8, 7])

    def test_shrink_preserves_identity_and_erased_nvs_reserve(self):
        for split in (False, True):
            original = fixture(split=split)
            after, proof = m.compact_peer_cache(original)
            self.assertTrue(proof['changed'])
            self.assertEqual(after[64:160], original[64:160])
            self.assertEqual(after[-4096:], original[-4096:])
            blob = public_blob(after)
            self.assertEqual(len(blob), 280)
            self.assertEqual(struct.unpack_from('<HH', blob), (3, 8))
            self.assertEqual([struct.unpack_from('<I', blob, 4 + 92 * i)[0] for i in range(3)], [8, 7, 6])
            self.assertFalse(proof['authKeyFileAccess'])
            self.assertEqual(m.compact_peer_cache(after)[0], after)

    def test_legacy_and_padded_small_tables_also_fit_c3(self):
        for original in (fixture(legacy=True), fixture(count=1, padded=True)):
            after, proof = m.compact_peer_cache(original)
            self.assertTrue(proof['changed'])
            self.assertEqual(len(public_blob(after)), 4 + 92 * proof['c3Peers'])

    def test_absent_or_already_portable_cache_is_unchanged(self):
        for original in (fixture(cache=False), fixture(count=1), fixture(count=3)):
            after, proof = m.compact_peer_cache(original)
            self.assertEqual(after, original)
            self.assertFalse(proof['changed'])

    def test_invalid_crc_shape_and_incomplete_entries_fail_without_mutation(self):
        corrupt = bytearray(fixture())
        corrupt[192 + 10] ^= 1
        incomplete = bytearray(fixture())
        incomplete[32 + 4 // 4] &= ~(3 << ((4 % 4) * 2))
        for image in (corrupt, incomplete, bytearray(fixture(declared=9))):
            before = bytes(image)
            with self.assertRaises(ValueError):
                m.compact_peer_cache(image)
            self.assertEqual(bytes(image), before)


if __name__ == '__main__':
    unittest.main()
