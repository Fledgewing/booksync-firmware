import importlib.util
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location('list_timing', Path(__file__).resolve().parents[1] / 'emu012_list_timing.py')
m = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(m)


def rows(ms=1000):
    return [dict(panel=panel, root=root, offset=offset, rows=count, state=1,
                 ms=ms, queryMs=10, paintMs=50, displayMs=ms - 60)
            for panel, root, count, offsets in ((3, 0, 5, (0, 5, 0)), (4, 1, 3, (0, 3, 0)), (4, 2, 3, (0, 3, 0)))
            for offset in offsets]


class ListTimingTest(unittest.TestCase):
    def test_real_guest_draws_must_fit_each_device_budget(self):
        self.assertTrue(m.qualify(rows(), 'x4pro')['ok'])
        self.assertFalse(m.qualify(rows(1001), 'x4pro')['ok'])
        # A gray HALF+planes list frame (base placeholder pages) fails.
        self.assertFalse(m.qualify(rows(1539), 'x4pro')['ok'])
        self.assertTrue(m.qualify(rows(4000)[:3], 'x3')['ok'])
        self.assertFalse(m.qualify(rows(4001)[:3], 'x3')['ok'])

    def test_independent_draw_clock_checks_queue_latency_before_capture(self):
        intervals = [dict(observationUpperMs=1250, screenshotObservedGuestMs=9000)] * 9
        self.assertTrue(m.qualify(rows(), 'x4pro', intervals)['ok'])
        intervals[0] = dict(observationUpperMs=1251)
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

    def test_pro_exercise_samples_draw_before_capture_and_pages_saved_series(self):
        import json
        import shutil
        import tempfile
        from types import SimpleNamespace
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            (out / 'shots').mkdir()
            seed = out / 'seed.png'
            seed.write_bytes(b'fixture')
            class Session:
                args = SimpleNamespace(device='x4pro', baseline=False)
                def __init__(self):
                    self.out, self.now, self.root, self.offset = out, 0, 0, 0
                    self.records, self.events, self.activations = [], [], []
                def log(self): return '\n'.join(line for at, line in self.records if at <= self.now)
                def command(self, verb, *steps):
                    for step in steps:
                        self.events.append(step)
                        self.now += 100 if step.startswith('wait:') else 20
                        if step in ('touch:120,140', 'touch:120,450', 'touch:350,450'):
                            self.root = {'touch:120,140': 0, 'touch:120,450': 1, 'touch:350,450': 2}[step]
                            self.offset = 0
                        elif step.startswith('swipe:'):
                            self.offset = (5 if self.root == 0 else 3) if ':up:' in step else 0
                        else:
                            if step.startswith('hmp:screendump '):
                                target, _, device = step[len('hmp:screendump '):].rpartition(' ')
                                Path(target).write_bytes(b'P6\n1 1\n255\n' + bytes((self.root, self.offset, 255 if device == 'panel' else 0)))
                            continue
                        data = dict(panel=3 if self.root == 0 else 4, root=self.root, offset=self.offset,
                                    rows=5 if self.root == 0 else 3, state=1, ms=500,
                                    queryMs=10, paintMs=20, displayMs=470)
                        self.records.append((self.now + 2000, '[BSLIST] Draw ' + ' '.join(k + '=' + str(data[k]) for k in m.FIELDS)))
                        self.activations.append(self.now + 500)
                    return json.dumps(dict(step=steps[-1].split(':')[0], guest_ms=self.now, panel_refreshes=sum(at <= self.now for at in self.activations)))
            session = Session()
            navigation = iter(('Home', 'Library', 'Authors Series On card'))
            def ocr(path):
                from PIL import Image
                with Image.open(path) as image:
                    if image.getpixel((0, 0))[2] != 255: return 'Unrelated primary display'
                if session.root == 2: return 'Series\nSaved view'
                title = 'All books' if session.root == 0 else 'Authors'
                return title + ('\n2 / 2004' if session.offset else '\n1 / 2004')
            fake = SimpleNamespace(capture_text=lambda *_: (next(navigation), seed), ensure_home=lambda *_: None,
                                   screen=lambda *_: None, ocr=ocr, r=SimpleNamespace(shutil=shutil))
            with patch.object(m, 'm', fake): result = m.exercise(session, out, ['tour'])
            self.assertTrue(result['listTiming']['ok'])
            self.assertEqual(len(result['listTiming']['draws']), 9)
            self.assertTrue(all(row['observationUpperMs'] < 800 for row in result['listTiming']['screenIntervals']))
            self.assertIsNone(result['listTiming']['screenIntervals'][-1]['pages'])
            for i, event in enumerate(session.events):
                if event.startswith('hmp:screendump '):
                    self.assertTrue(any(e.endswith('-panel') for e in session.events[max(0, i - 2):i]))

    def test_delivery_clock_excludes_only_runner_pre_injection_wait(self):
        from types import SimpleNamespace
        before = dict(guest_ms=100, panel_refreshes=3)
        session = SimpleNamespace(command=lambda *_: '{"step":"press","guest_ms":1400}')
        self.assertEqual(m.deliver_input(session, before, 'press:confirm'),
                         dict(guest_ms=1400, preInputGuestMs=100, panel_refreshes=3))
        session.command = lambda *_: '{"step":"wait","guest_ms":1400}'
        with self.assertRaises(ValueError): m.deliver_input(session, before, 'press:confirm')

    def test_x3_native_fixture_selects_existing_local_only_service(self):
        import struct
        data = m.local_choice()
        self.assertEqual(len(data), 16)
        self.assertEqual(data[:12], b'BSV1\1' + b'\0' * 7)
        checksum = 2166136261
        for byte in data[:12]: checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
        self.assertEqual(struct.unpack_from('<I', data, 12)[0], checksum)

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
        self.assertEqual(m.draws(line.replace('ms=1000', 'ms=-1')), [])
        self.assertFalse(m.qualify([], 'x4pro')['ok'])


if __name__ == '__main__':
    unittest.main()
