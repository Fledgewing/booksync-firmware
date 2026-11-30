#!/usr/bin/env python3
"""Independent IDF receipt, cross-language framing and unsupported-input refusal."""
from pathlib import Path
import hashlib
import importlib.util
import struct
import tempfile
import unittest
import zlib
root = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('descriptor',root/'scripts/booksync_update_descriptor.py')
codec = importlib.util.module_from_spec(spec); spec.loader.exec_module(codec)
class Packer(unittest.TestCase):
    def test_matches_independently_built_idf_partition_receipt(self):
        # Produced by ESP-IDF 5.5.5 gen_esp32part.py for the unchanged repo CSV.
        self.assertEqual(hashlib.sha256(codec.partition_bytes(root/'partitions.csv')).hexdigest(),
                         'bd0f7954aca2ef7d925ee21aaa1f3dc8822d1d6ce5cbbd26a135e5886bfff6ce')
    def test_unknown_partition_flags_refuse(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'partitions.csv'
            p.write_text('app0,app,ota_0,0x10000,0x640000,encrypted\n')
            with self.assertRaises(ValueError): codec.partition_bytes(p)
    def test_explicit_version_and_authorization_are_image_bytes(self):
        record=codec.encode(1,bytes([42])+bytes(31),bytes([7])+bytes(31),'0.12.0-preview.1',bytes([5])+bytes(31))
        self.assertEqual(len(record),168)
        self.assertEqual(record[17],1)
        self.assertEqual(record[84],5)
        self.assertEqual(record[116:133],b'0.12.0-preview.1\0')
        self.assertEqual(struct.unpack('<I',record[164:])[0],zlib.crc32(record[:164]))
        self.assertEqual(codec.encode(1,bytes([42])+bytes(31),bytes(32),'0.12.0')[84:116],bytes(32))
    def test_invalid_identity_and_board_refuse(self):
        for board in (0,4):
            with self.assertRaises(ValueError): codec.encode(board,bytes([1])*32,bytes(32),'0.12.0')
        with self.assertRaises(ValueError): codec.encode(1,bytes(32),bytes(32),'0.12.0')
        with self.assertRaises(ValueError): codec.encode(1,bytes([1])*32,bytes(32),'a'*48)
if __name__=='__main__': unittest.main()
