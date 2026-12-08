import importlib.util
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location('list_timing', Path(__file__).resolve().parents[1] / 'emu012_list_timing.py')
m = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(m)


def rows(ms=2000):
    return [dict(panel=panel, root=root, offset=offset, rows=count, state=1,
                 ms=ms, queryMs=10, paintMs=50, displayMs=ms - 60)
            for panel, root, count, offsets in ((3, 0, 5, (0, 5, 0)), (4, 1, 3, (0, 3, 0)), (4, 2, 3, (0, 3, 0)))
            for offset in offsets]


class ListTimingTest(unittest.TestCase):
    def test_real_guest_draws_must_fit_each_device_budget(self):
        self.assertTrue(m.qualify(rows(), 'x4pro')['ok'])
        self.assertFalse(m.qualify(rows(2001), 'x4pro')['ok'])
        self.assertTrue(m.qualify(rows(4000)[:3], 'x3')['ok'])
        self.assertFalse(m.qualify(rows(4001)[:3], 'x3')['ok'])

    def test_independent_draw_clock_checks_queue_latency_before_capture(self):
        intervals = [dict(observationUpperMs=2250, screenshotObservedGuestMs=9000)] * 9
        self.assertTrue(m.qualify(rows(), 'x4pro', intervals)['ok'])
        intervals[0] = dict(observationUpperMs=2251)
        self.assertFalse(m.qualify(rows(), 'x4pro', intervals)['ok'])
        self.assertFalse(m.qualify(rows(), 'x4pro', intervals[:-1])['ok'])

    def test_missing_or_unchanged_swipe_and_error_pages_cannot_pass(self):
        for change in ('missing', 'unchanged', 'empty', 'error', 'wrong-root'):
            sample = rows(500)
            if change == 'missing': sample.pop()
            if change == 'unchanged': sample[1]['offset'] = 0
            if change == 'empty': sample[0]['rows'] = 0
            if change == 'error': sample[3]['state'] = 4
            if change == 'wrong-root': sample[4]['root'] = 0
            self.assertFalse(m.qualify(sample, 'x4pro')['ok'], change)

    def test_native_fixture_wait_requires_a_checked_complete_count(self):
        import struct
        header = bytearray(48)
        header[:4] = b'BSI1'
        for offset, value in ((8, 1), (12, 1), (32, 10020), (36, 1224)):
            struct.pack_into('<I', header, offset, value)
        checksum = 2166136261
        for byte in header[:44]: checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
        struct.pack_into('<I', header, 44, checksum)
        self.assertEqual(m.native_count(header), 10020)
        self.assertIsNone(m.native_count(header[:-1]))
        header[32] ^= 1
        self.assertIsNone(m.native_count(header))
        self.assertFalse(m.qualify(rows(500), 'x3')['ok'])

    def test_parser_retains_only_fixed_vocabulary_numeric_evidence(self):
        line = '[42] [INF] [BSLIST] Draw ' + ' '.join(k + '=' + str(rows()[0][k]) for k in m.FIELDS)
        self.assertEqual(m.draws(line), [rows()[0]])
        self.assertEqual(m.draws(line + ' PRIVATE'), [])
        self.assertEqual(m.draws(line.replace('ms=2000', 'ms=-1')), [])
        self.assertFalse(m.qualify([], 'x4pro')['ok'])


if __name__ == '__main__':
    unittest.main()
