#!/usr/bin/env python3
"""Negative controls: the widget aggregate must never hide a partial/failing run."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('widget_host', Path(__file__).with_name('widget-host.py'))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class WidgetHostRunnerTest(unittest.TestCase):
    def run_fake(self, first):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = root / 'targets.json'
            manifest.write_text(json.dumps([dict(target=n, executable=n) for n in ('First', 'Second')]))
            commands = []

            def execute(command, **kwargs):
                commands.append(command)
                self.assertIn('--gtest_filter=*', command)
                self.assertIn('--gtest_also_run_disabled_tests', command)
                self.assertFalse(any(k.startswith('GTEST_') for k in kwargs['env']))
                data = dict(first) if command[0] == 'First' else dict(tests=1, failures=0)
                case_result = data.pop('case_result', 'COMPLETED')
                data['testsuites'] = [dict(testsuite=[dict(status='RUN', result=case_result)
                                                   for _ in range(data['tests'])])]
                report = Path(command[-1].split('json:', 1)[1])
                report.write_text(json.dumps(data))
                return SimpleNamespace(returncode=1 if data.get('failures') else 0)

            with patch.dict(os.environ, GTEST_FILTER='OnlyOne', GTEST_TOTAL_SHARDS='8'), \
                    patch.object(runner.subprocess, 'run', side_effect=execute), \
                    contextlib.redirect_stdout(io.StringIO()):
                result = runner.run_suite(manifest, root / 'out')
            summary = json.loads((root / 'out/summary.json').read_text())
            self.assertEqual([c[0] for c in commands], ['First', 'Second'])
            return result, summary

    def test_failure_is_reported_and_other_executables_still_run(self):
        result, summary = self.run_fake(dict(tests=3, failures=1))
        self.assertEqual(result, 1)
        self.assertFalse(summary['passed'])
        self.assertEqual(summary['tests'], 4)

    def test_all_executables_pass_with_no_ambient_filter_or_shards(self):
        result, summary = self.run_fake(dict(tests=3, failures=0))
        self.assertEqual(result, 0)
        self.assertTrue(summary['passed'])
        self.assertEqual(summary['executables'], 2)

    def test_empty_test_binary_and_skipped_tests_fail(self):
        for data in (dict(tests=0, failures=0), dict(tests=1, failures=0, skipped=1),
                     dict(tests=1, failures=0, case_result='SKIPPED')):
            with self.subTest(data=data):
                self.assertEqual(self.run_fake(data)[0], 1)

    def test_empty_or_duplicate_inventory_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / 'targets.json'
            for targets in ([], [dict(target='Same'), dict(target='Same')]):
                path.write_text(json.dumps(targets))
                with self.assertRaises(ValueError):
                    runner.run_suite(path, Path(temporary) / 'out')


if __name__ == '__main__':
    unittest.main()
