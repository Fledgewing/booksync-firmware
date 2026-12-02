#!/usr/bin/env python3
"""D1: prove counted transformations cover the pinned input without mutating it."""
from pathlib import Path
import hashlib
import runpy
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[3]
API = runpy.run_path(str(ROOT / 'tailnet/packet_sources.py'))
class PacketSource(unittest.TestCase):
    def test_pinned_sources_are_complete_idempotent_and_drift_checked(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            for name, count in API['SOURCES'].items():
                source = ROOT / 'tailnet/third_party/microlink/components/microlink/src' / name
                before = source.read_bytes()
                generated = API['prepare'](source, output / name)
                self.assertEqual(generated.read_text().count('tailnet_packet_malloc('), count)
                timestamp = generated.stat().st_mtime_ns
                API['prepare'](source, generated)
                self.assertEqual(timestamp, generated.stat().st_mtime_ns)
                self.assertEqual(before, source.read_bytes())
                changed = output / 'bad' / name
                changed.parent.mkdir(exist_ok=True)
                changed.write_text('// drift')
                with self.assertRaises(RuntimeError):
                    API['prepare'](changed, output / 'bad-output.c')
    def test_socket_copy_uses_strict_allocator_and_rejects_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'NetworkClient.cpp'
            source.write_text('#include "NetworkClient.h"\n      _buffer = (uint8_t *)malloc(_size);\n')
            output = Path(directory) / 'copy.cpp'
            API['prepare_network'](source, output)
            self.assertIn('tailnet_packet_malloc(_size) : malloc(_size)', output.read_text())
            timestamp = output.stat().st_mtime_ns
            API['prepare_network'](source, output)
            self.assertEqual(timestamp, output.stat().st_mtime_ns)
            source.write_text('// drift')
            with self.assertRaises(RuntimeError):
                API['prepare_network'](source, output)
    def test_physical_build_wires_policy_only_for_psram_profiles(self):
        source = (ROOT / 'tailnet/tailnet_build.py').read_text()
        self.assertIn('if has_psram and name in packet_api["SOURCES"]:', source)
        self.assertIn('source))', source)
        self.assertIn('if has_psram:\n        # Software lwIP heap only;', source)
        self.assertIn('"-Wl,--wrap=mem_malloc", "-Wl,--wrap=mem_calloc"', source)
        self.assertIn('env.AddBuildMiddleware(external_socket_rx, "*Network/src/NetworkClient.cpp")', source)
if __name__ == '__main__':
    unittest.main()
