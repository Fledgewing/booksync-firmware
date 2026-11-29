#!/usr/bin/env python3
"""Independent BAR1 framing and privacy checks for the read-only inspector."""
import importlib.util
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / 'src/booksync/server/bookorbit/recovery.py'
spec = importlib.util.spec_from_file_location('recovery', SCRIPT)
recovery = importlib.util.module_from_spec(spec)
spec.loader.exec_module(recovery)


def seal(raw):
    value = 2166136261
    for byte in raw[12:]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return raw[:8] + struct.pack('<I', value) + raw[12:]


def record(maximum=False):
    parts = [b'2026-01-02 03:04:05', b'', b'/p\0x', b'/e', b'future', b'', b'',
             b't', b'private-note', b'c', b'z', b'0123']
    if maximum:
        parts = [b'x' * n for n in (19, 19, 4000, 4000, 32, 32, 32, 10000, 5000, 500, 500, 32)]
    header = struct.pack('<4sIIQQIHBB16s12HBB2x', b'BAR1', 80 + sum(map(len, parts)), 0,
                         0x0102030405060708, 0x11223344556677, 91, 0x8000, 2, 1,
                         bytes(range(16)), *map(len, parts), 2, 3)
    return seal(header + b''.join(parts))


def spool(pending=False):
    source = b'\1' + bytes(15) + b'\2' + bytes(15) + b'\3' + bytes(31)
    server, account, document = b'server-token', b'account-token', b'document-token'
    payload = b'BSO2' + struct.pack('<6H', 1, 2, len(server), len(account), 1, 0) + source + b'/b' + server + account + b'p'
    rows, keys = (600, 0) if pending else (2, 1024)
    header = bytearray(136)
    header[:4] = b'BAP1' if pending else b'BAF1'
    struct.pack_into('<HBB3Q4I', header, 12, 63, 0, 0, 4, 5, 7, 0, 16, rows, keys)
    header[56:120] = source
    parts = (server, account, payload, document)
    struct.pack_into('<4HQ', header, 120, *map(len, parts), 9)
    raw = header + b''.join(parts) + record(True) * rows + (b'0123456789abcdef0123456789abcdef2026-01-02 03:04:05' * keys)
    struct.pack_into('<I', raw, 4, len(raw))
    return seal(raw)


def native_identity():
    header = bytearray(104)
    header[:4] = b'BUI1'
    struct.pack_into('<Q', header, 4, 7)
    header[16], header[32], header[48], header[64] = 4, 1, 2, 3
    parts = (b'server-token', b'account-token')
    struct.pack_into('<2H', header, 96, *map(len, parts))
    value = recovery.checksum(header[:100])
    struct.pack_into('<I', header, 100, recovery.checksum(b''.join(parts), value))
    return bytes(header) + b''.join(parts)


def native_storage(replica):
    parts = (b'server-token', b'account-token', b'document-token')
    header = bytearray(184 if replica else 176)
    header[:4] = b'BNR1' if replica else b'BNL1'
    source = b'\1' + bytes(15) + b'\2' + bytes(15) + b'\3' + bytes(31)
    if replica:
        header[12] = 1
        struct.pack_into('<Q', header, 16, 2)
        header[24:40] = bytes(range(16))
        header[40:104] = source
        header[104], header[136] = 5, 6
        struct.pack_into('<3H2I', header, 168, *map(len, parts), 0, len(record()))
        canonical = bytearray(record())
        canonical[77] = 0
        body = b''.join(parts) + seal(canonical)
    else:
        struct.pack_into('<3HQ', header, 14, *map(len, parts), 2)
        header[28:92] = source
        header[92], header[124] = 5, 5
        body = b''.join(parts)
    struct.pack_into('<I', header, 4, len(header) + len(body))
    return seal(header + body)


class RecoveryTest(unittest.TestCase):
    def test_index_and_rejected_replica_are_bounded_private_metadata(self):
        parts = (b'server-token', b'account-token', b'document-token')
        header = bytearray(92)
        header[:4] = b'BNI1'
        header[20], header[36], header[52] = 1, 2, 3
        struct.pack_into('<I', header, 16, 2)
        struct.pack_into('<3H', header, 84, *map(len, parts))
        raw = header + b''.join(parts) + b'\1' + bytes(15) + b'\2' + bytes(15)
        struct.pack_into('<I', raw, 4, len(raw))
        index = seal(raw)
        rejected = bytearray(native_storage(True))
        rejected[:4], rejected[12] = b'BNR2', 3
        rejected[104:168] = bytes(64)
        rejected = seal(rejected)
        for data in (index, rejected):
            self.assertTrue(recovery.inspect_stream(io.BytesIO(data))['valid'])
            for at in range(len(data)):
                with self.assertRaises(ValueError):
                    recovery.inspect_stream(io.BytesIO(data[:at]))
        self.assertNotIn('server-token', json.dumps(recovery.inspect_stream(io.BytesIO(index))))
        raw[-16:] = raw[-32:-16]
        with self.assertRaises(ValueError):
            recovery.inspect_stream(io.BytesIO(seal(raw)))

    def test_native_storage_metadata_without_private_values(self):
        for tag, data in ((b'BUI1', native_identity()), (b'BNR1', native_storage(True)),
                          (b'BNL1', native_storage(False))):
            with self.subTest(tag=tag):
                summary = recovery.inspect_stream(io.BytesIO(data))
                self.assertEqual(summary['format'], tag.decode())
                self.assertEqual(summary['bytes'], len(data))
                for secret in ('server-token', 'account-token', 'document-token', 'private-note'):
                    self.assertNotIn(secret, json.dumps(summary))
                for at in range(len(data)):
                    damaged = bytearray(data)
                    damaged[at] ^= 1
                    with self.assertRaises(ValueError):
                        recovery.inspect_stream(io.BytesIO(damaged))
                for end in range(len(data)):
                    with self.assertRaises(ValueError):
                        recovery.inspect_stream(io.BytesIO(data[:end]))
                with self.assertRaises(ValueError):
                    recovery.inspect_stream(io.BytesIO(data + b'x'))

    def test_native_storage_semantics_survive_a_resealed_checksum(self):
        for replica in (False, True):
            valid = native_storage(replica)
            cases = [(13, 2), (16 if replica else 20, 0), (182 if replica else 172, 1)]
            if replica:
                cases += [(12, 3), (14, 1), (24, 255)]
            else:
                cases += [(12, 1), (124, 6)]
            for at, value in cases:
                damaged = bytearray(valid)
                damaged[at] = value
                # A changed UUID is structurally valid; mismatch is rejected by
                # the scoped worker loader, not this identity-free inspector.
                if replica and at == 24:
                    continue
                with self.subTest(replica=replica, offset=at), self.assertRaises(ValueError):
                    recovery.inspect_stream(io.BytesIO(seal(damaged)))
        damaged = bytearray(native_identity())
        damaged[12] = 2
        value = recovery.checksum(damaged[:100])
        struct.pack_into('<I', damaged, 100, recovery.checksum(damaged[104:], value))
        with self.assertRaises(ValueError):
            recovery.inspect_stream(io.BytesIO(damaged))

    def test_streams_full_capture_and_six_hundred_row_reply(self):
        class Bounded(io.BytesIO):
            def read(self, count=-1):
                self.assert_bound(count)
                return super().read(count)
            @staticmethod
            def assert_bound(count):
                if not 0 <= count <= 32768:
                    raise AssertionError('unbounded recovery read')
        for pending in (False, True):
            data = spool(pending)
            result = recovery.inspect_stream(Bounded(data))
            self.assertEqual(result['rows'], 600 if pending else 2)
            self.assertEqual(result['keys'], 0 if pending else 1024)
            self.assertNotIn('token', json.dumps(result))

    def test_spool_rejects_truncation_corruption_and_bad_outer_checksum(self):
        data = spool()
        for broken in (data[:-1], data + b'x', data[:100], data[:136], data[:500]):
            with self.assertRaises(ValueError):
                recovery.inspect_stream(io.BytesIO(broken))
        broken = bytearray(data)
        broken[-1] ^= 1
        with self.assertRaises(ValueError):
            recovery.inspect_stream(io.BytesIO(broken))

    def test_complete_fields_unknown_bytes_and_maximum_lengths(self):
        for data in (record(), record(True)):
            result = recovery.inspect_record(data)
            self.assertEqual(result['format'], 'BAR1')
            self.assertEqual(result['bytes'], len(data))
            self.assertTrue(result['valid'])

    def test_every_truncation_mutation_and_trailing_data_is_rejected(self):
        data = record()
        for size in range(len(data)):
            with self.subTest(size=size), self.assertRaises(ValueError):
                recovery.inspect_record(data[:size])
        for offset in (0, 12, 34, 52, 76, 77, len(data) - 1):
            damaged = bytearray(data)
            damaged[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                recovery.inspect_record(damaged)
        with self.assertRaises(ValueError):
            recovery.inspect_record(data + b'x')

    def test_reserved_values_and_contradictory_receipts_fail_even_with_valid_checksum(self):
        for offset, value in ((34, 3), (35, 2), (76, 3), (77, 2), (78, 1)):
            damaged = bytearray(record())
            damaged[offset] = value
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                recovery.inspect_record(seal(damaged))

    def test_cli_preserves_the_file_and_reports_no_private_fields(self):
        (ROOT / 'build').mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='annotation-recovery-', dir=ROOT / 'build') as temporary:
            path = Path(temporary) / 'row.bin'
            data = record()
            path.write_bytes(data)
            result = subprocess.run([sys.executable, str(SCRIPT), str(path)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0)
            summary = json.loads(result.stdout)
            self.assertEqual(summary['format'], 'BAR1')
            self.assertNotIn('private-note', result.stdout)
            self.assertNotIn('/p', result.stdout)
            self.assertEqual(path.read_bytes(), data)
            self.assertEqual(list(Path(temporary).iterdir()), [path])


class RuntimeRecovery(unittest.TestCase):
    def fixtures(self):
        scope = b'BSC3' + struct.pack('<I', 1) + bytes(range(32)) + bytes(range(1, 17)) + bytes(range(2, 18))
        choice = b'BSV1' + struct.pack('<IHH', 1, 1, 0)
        check = b'BCK1' + struct.pack('<IQHH', 1, 1735689600, 6, 7)
        check += struct.pack('<I', recovery.checksum(b'serveraccount', recovery.checksum(check))) + b'serveraccount'
        archive = b'BNA1' + struct.pack('<IIQI', 1, 2, 9, 0) + struct.pack('<QQ', 3, 9)
        source = bytes([1]) + bytes(15) + bytes([2]) + bytes(15) + bytes([3]) + bytes(31)
        payload = struct.pack('<4s6H', b'BSO3', 1, 10, 6, 7, 5, 0) + source + b'/book.epubserveraccountproof'
        prepared = b'BPC1' + struct.pack('<II', len(payload), recovery.checksum(payload)) + payload
        sample = bytearray(140)
        sample[:4] = b'BSC2'
        sample[4] = 1
        struct.pack_into('<Q', sample, 132, 7)
        promotion = b'BPD1' + struct.pack('<QQB', 1, 7, 1) + sample
        return [prepared, promotion, scope + struct.pack('<I', recovery.checksum(scope)),
                choice + struct.pack('<I', recovery.checksum(choice)), check,
                archive + struct.pack('<I', recovery.checksum(archive))]

    def test_runtime_records_round_trip_without_private_fields(self):
        for data in self.fixtures():
            with self.subTest(tag=data[:4]):
                result = recovery.inspect_stream(io.BytesIO(data))
                self.assertTrue(result['valid'])
                self.assertNotIn('server', json.dumps(result))

    def test_runtime_truncation_trailing_and_corruption_fail_closed(self):
        for data in self.fixtures():
            for end in range(len(data)):
                with self.assertRaises(ValueError):
                    recovery.inspect_stream(io.BytesIO(data[:end]))
            for broken in (data + b'x', data[:-1] + bytes([data[-1] ^ 1])):
                with self.assertRaises(ValueError):
                    recovery.inspect_stream(io.BytesIO(broken))

    def test_archive_inspection_streams_in_eight_byte_steps(self):
        class Bounded(io.BytesIO):
            def read(self, size=-1):
                if size < 0 or size > 20:
                    raise AssertionError('unbounded runtime inspection')
                return super().read(size)
        self.assertTrue(recovery.inspect_stream(Bounded(self.fixtures()[-1]))['valid'])


if __name__ == '__main__':
    unittest.main()
