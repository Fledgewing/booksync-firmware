#!/usr/bin/env python3
"""Exercise the actual menu capture action against a pending focus render."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'src/simulator/SimulatorSmokeTest.cpp'


def action_body():
    source = SOURCE.read_text()
    return source.split('case ScriptActionType::CaptureMenuNavigation: {', 1)[1].split(
        'case ScriptActionType::WaitForNavigationHold:', 1)[0].rsplit('}', 1)[0]


class CaptureCompletionTest(unittest.TestCase):
    def test_pending_render_and_rejection(self):
        # The displayed row deliberately lags the accepted input. Taking the
        # drawing mutex alone cannot update it; only completion publishes it.
        harness = r'''
#include <cstdlib>
#include <cstdio>
enum class RequestUpdateResult { Rendered, Rejected };
bool locked = false, captured = false, rejected = false;
int inputRow = 9, displayedRow = 8;
struct Manager {
  RequestUpdateResult requestUpdateAndWait() {
    if (locked) std::exit(20);
    if (rejected) return RequestUpdateResult::Rejected;
    displayedRow = inputRow;
    return RequestUpdateResult::Rendered;
  }
} activityManager;
struct RenderLock {
  RenderLock() { locked = true; }
  ~RenderLock() { locked = false; }
};
void fail(const char*) { throw 1; }
void captureStatusBarScreen(const char*) {
  if (!locked) std::exit(21);
  captured = true;
  if (displayedRow != inputRow) std::exit(22);
}
struct { const char* label = "Controls"; } action;
void run() { switch (0) { case 0: { BODY } } }
int main(int argc, char**) {
  rejected = argc > 1;
  try { run(); } catch (int) { return rejected && !captured ? 0 : 23; }
  return !rejected && captured && displayedRow == inputRow ? 0 : 24;
}
'''
        compiler = shutil.which('c++')
        self.assertIsNotNone(compiler)
        with tempfile.TemporaryDirectory(prefix='capture-completion-') as directory:
            path = Path(directory)
            for name, body in [('actual', action_body()),
                               ('old-lock-only', 'RenderLock lock; captureStatusBarScreen(action.label); break;')]:
                source = path / (name + '.cpp')
                executable = path / name
                source.write_text(harness.replace('BODY', body))
                subprocess.run([compiler, '-std=c++17', str(source), '-o', str(executable)], check=True)
                if name == 'actual':
                    self.assertEqual(subprocess.run([str(executable)]).returncode, 0)
                    self.assertEqual(subprocess.run([str(executable), 'reject']).returncode, 0)
                else:
                    # Negative control: the old action reads the previous row.
                    self.assertEqual(subprocess.run([str(executable)]).returncode, 22)


if __name__ == '__main__':
    unittest.main()
