import importlib.util
import json
from pathlib import Path
import re
import struct
import tempfile
from types import SimpleNamespace
import unittest


def load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).resolve().parents[1] / (name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


upgrade = load('emu012_upgrade_library')
fault = load('emu012_tailnet')


def segment(rows):
    data = struct.pack('<II', 0x42535031, len(rows))
    for key, value in rows:
        key = key.encode()
        data += struct.pack('<II', len(key), len(value) if value is not None else 0xffffffff) + key
        if value is not None:
            data += value
    return data


class UpgradeLibraryTests(unittest.TestCase):
    def test_committed_saved_011_count_and_prefix_tombstones(self):
        records = [('bulk/active', b'a'), ('bulk/a/ids', struct.pack('<3q', 1, 2, 3)), ('bulk/a/complete', b'1')]
        files = {'page-journal/head': b'1 0 1', 'page-journal/a/0': segment(records)}
        self.assertEqual(upgrade.legacy_count(files.__getitem__), 3)
        files['page-journal/a/0'] = segment(records + [('bulk/a/', None)])
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            upgrade.legacy_count(files.__getitem__)

    def test_truncation_duplicates_and_uncommitted_tails_cannot_prove_10k(self):
        records = [('bulk/active', b'a'), ('bulk/a/ids', struct.pack('<2q', 1, 1)), ('bulk/a/complete', b'1')]
        files = {'page-journal/head': b'1 0 1', 'page-journal/a/0': segment(records)}
        with self.assertRaisesRegex(ValueError, 'ids-invalid'):
            upgrade.legacy_count(files.__getitem__)
        files['page-journal/a/0'] = segment(records)[:-1]
        with self.assertRaisesRegex(ValueError, 'value-invalid'):
            upgrade.legacy_count(files.__getitem__)
        files['page-journal/head'] = b'0 0 0'
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            upgrade.legacy_count(files.__getitem__)


class TailnetFaultTests(unittest.TestCase):
    def observe(self, samples, receipt=True):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            (directory / 'boot-tailnet').mkdir()
            if receipt:
                (directory / 'fault-receipt.json').write_text('{"activatedGuestNs":0}')
            monitor = SimpleNamespace(call=lambda command, **kw: 3000000 if command == 'qom-get' else None, close=lambda: None)
            values = iter(samples)
            def command(*steps):
                if any(str(step).startswith('heap:') for step in steps):
                    return ''
                guest, calls, ready = next(values)
                return '\n'.join(json.dumps({'step': 'hmp', 'guest_ms': guest, 'output': output})
                                 for output in (f'1: {calls} 0', f'2: {ready}'))
            m = SimpleNamespace(r=SimpleNamespace(QMP=lambda _: monitor),
                                monitor_words=lambda row: [int(x) for x in re.findall(r'\d+', row['output'].split(':')[1])])
            session = SimpleNamespace(directory=directory, args=SimpleNamespace(reports=directory),
                                      log=lambda: '', command=command)
            with patch.object(fault, 'addresses', return_value=(1, 2)):
                return fault.observe(m, session, None)

    def test_baseline_allocation_while_delayed_is_a_failure(self):
        with self.assertRaisesRegex(ValueError, 'http-before-tailnet-ready'):
            self.observe([(4000, 1, 0), (5000, 1, 1)])

    def test_candidate_must_wait_then_actually_open_http(self):
        result = self.observe([(4000, 0, 0), (5000, 1, 1)])
        self.assertFalse(result['httpBeforeTunnel'])
        self.assertTrue(result['firstHttpAfterTunnel'])
        with self.assertRaisesRegex(ValueError, 'not-proven'):
            self.observe([(4000, 1, 1)])


if __name__ == '__main__':
    unittest.main()
