#!/usr/bin/env python3
"""Check resolved profile filters and active retained-to-owned navigation edges."""
import configparser
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[3]
NATIVE = ('AboutActivity', 'ScreenCalibrationActivity', 'FrontlightTimePickerActivity')

class RetainedSettingsRoutes(unittest.TestCase):
    def test_every_profile_excludes_duplicate_activities_and_keeps_escape_policy(self):
        config = configparser.ConfigParser(interpolation=None, strict=False)
        config.read(ROOT / 'platformio.ini')
        def value(section, option):
            if not config.has_option(section, option):
                return value(config.get(section, 'extends'), option)
            text = config.get(section, option)
            return re.sub(r'\$\{([^}:]+)\.([^}]+)\}', lambda m: value(m[1], m[2]), text)
        for profile in ('default', 'x4-pro', 'x4-classic', 'simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'):
            with self.subTest(profile=profile):
                filters = value('env:' + profile, 'build_src_filter')
                for name in NATIVE:
                    self.assertIn('-<activities/settings/' + name + '.cpp>', filters)
                self.assertIn('-DBOOKSYNC_OWNED_SETTINGS_LEAVES=1', value('env:' + profile, 'build_flags'))
                self.assertNotIn('-DCROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE=0', value('env:' + profile, 'build_flags'))

    def active(self, file, profile):
        text = (ROOT / file).read_text()
        text = re.sub(r'^\s*#\s*include[^\n]*', '', text, flags=re.M)
        return subprocess.check_output(['c++', '-E', '-P', '-x', 'c++', '-DBOOKSYNC_OWNED_SETTINGS_LEAVES=1', '-DSIMULATOR=1',
                                        '-D' + profile + '=1', '-'], input=text, text=True)

    def test_native_entries_call_owned_factories_without_native_construction(self):
        for profile in ('FREEINK_DEVICE_X3', 'FREEINK_DEVICE_X4PRO', 'FREEINK_DEVICE_X4CLASSIC'):
            for file in ('src/activities/settings/SettingsActivity.cpp', 'src/simulator/SimulatorSmokeTest.cpp'):
                with self.subTest(profile=profile, file=file):
                    code = self.active(file, profile)
                    for name in NATIVE:
                        self.assertNotRegex(code, r'(?:make_unique|makeUniqueNoThrow)\s*<\s*' + name + r'\b')
                        self.assertNotRegex(code, r'\bnew\s+' + name + r'\b')
                    if file.endswith('/SettingsActivity.cpp'):
                        self.assertIn('booksync::showAbout(renderer, mappedInput)', code)
                        for entry in ('Calibration', 'LightSchedule', 'LightStart', 'LightEnd'):
                            self.assertIn('booksync::SettingsControlEntry::' + entry, code)

    def test_native_web_routes_remain_registered(self):
        code = (ROOT / 'src/network/CrossPointWebServer.cpp').read_text()
        for path, methods in (('/settings', ('GET',)), ('/api/settings', ('GET','POST')), ('/api/status-bars', ('GET','POST'))):
            for method in methods:
                self.assertIn('server->on("' + path + '", HTTP_' + method, code)

if __name__ == '__main__':
    unittest.main()
