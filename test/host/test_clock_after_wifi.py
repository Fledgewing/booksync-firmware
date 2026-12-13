#!/usr/bin/env python3
"""BookSync Wi-Fi joins must start SNTP (TrustedTime contract).

A device test of 0.12 on the X4 Pro showed Home with no time and empty
reading-stats cards: BookSync's own sync joined Wi-Fi without ever starting
SNTP, so the clock stayed Unknown for the whole session. C3 builds keep their
RTC time and skip SNTP, whose allocations land at the sync's heap low point.
"""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/test'))
from boundary import code_only

SYNC = ROOT / 'src/booksync/system/LibrarySync.cpp'


def function_body(source, signature):
    start = source.index(signature)
    depth, i = 0, source.index('{', start)
    for j in range(i, len(source)):
        if source[j] == '{':
            depth += 1
        elif source[j] == '}':
            depth -= 1
            if depth == 0:
                return source[i:j + 1]
    raise AssertionError(f'unterminated {signature}')


class ClockAfterWifi(unittest.TestCase):
    def setUp(self):
        self.source = code_only(SYNC.read_text())

    def test_saved_wifi_join_starts_sntp(self):
        body = function_body(self.source, 'bool joinSavedWifi(')
        self.assertIn('connectSavedWifi(', body)
        self.assertRegex(body, r'#if FREEINK_FB_PSRAM\s*if \(connected\) trustedtime::startSync\(\);\s*#endif')

    def test_every_booksync_join_uses_the_clocked_join(self):
        # Direct connectSavedWifi calls would bypass SNTP again.
        calls = re.findall(r'\bconnectSavedWifi\(', self.source)
        self.assertEqual(len(calls), 1, 'only joinSavedWifi may call connectSavedWifi')
        self.assertIn('joinSavedWifi(permit)', function_body(self.source, 'bool connect()'))
        self.assertIn('joinSavedWifi(allowed)', self.source[self.source.index('bool connectLibraryNetwork('):])


if __name__ == '__main__':
    unittest.main()
