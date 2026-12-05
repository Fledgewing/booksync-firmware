"""Compile the real idle timer with a refresh longer than its sleep timeout."""

from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "src/main.cpp").read_text()
start = source.index(
    "  // Check for any user activity (button press or release) or active background work"
)
end = source.index("  if (userInputReceived) {", start)
activity = source[start:end]
start = source.index("  // Home-key taps are consumed until")
start = source.index(
    "  const unsigned long sleepTimeoutMs = SETTINGS.getSleepTimeoutMs();", start
)
end = source.index("  // Do not feed the wake gesture", start)
sleep = source[start:end]
code = (
    r"""
#include <atomic>
#include <cassert>
#include <cstdint>
#define LOG_DBG(...) ((void)0)
unsigned long now = 0;
unsigned long millis() { return now; }
bool userInputReceived = false, sleepAttemptEnded = false;
std::atomic<bool> storageTransitionAborted{false};
namespace UsbSerialFileTransfer { enum class ProcessResult { Idle, SyncActivity }; }
auto usbResult = UsbSerialFileTransfer::ProcessResult::Idle;
struct { bool hold = false; bool preventAutoSleep() { return hold; } } activityManager;
struct { bool saving = true; void setPowerSaving(bool value) { saving = value; } } powerManager;
struct { unsigned long timeout = 600000; auto getSleepTimeoutMs() { return timeout; } } SETTINGS;
namespace booksync { bool busy = false; bool librarySyncBusy() { return busy; } }
unsigned automaticSleeps = 0;
void enterDeepSleep(bool automatic) { assert(automatic); ++automaticSleeps; }
void tick() {
"""
    + activity
    + sleep
    + r"""
}
void reset() {
  userInputReceived = true;
  tick();
  userInputReceived = false;
}
int main() {
  reset();
  // Background work remains active across the old ten-minute cutoff,
  // including final publication and the join/teardown interval.
  booksync::busy = true;
  for (now = 1000; now <= 24 * 60000; now += 1000) {
    tick();
    assert(!automaticSleeps);
    assert(!powerManager.saving);
  }
  booksync::busy = false;
  const auto completed = now - 1000;
  now = completed + SETTINGS.timeout - 1;
  tick();
  assert(!automaticSleeps);
  ++now;
  tick();
  assert(automaticSleeps == 1);
  // Idle behavior and the existing foreground veto remain intact.
  reset();
  activityManager.hold = true;
  now += SETTINGS.timeout + 1;
  tick();
  assert(automaticSleeps == 1);
  activityManager.hold = false;
  now += SETTINGS.timeout;
  tick();
  assert(automaticSleeps == 2);
  SETTINGS.timeout = 0;
  now += 3600000;
  tick();
  assert(automaticSleeps == 2);
}
"""
)
with tempfile.TemporaryDirectory(prefix="emu012-background-sleep-") as directory:
    path = Path(directory)
    (path / "test.cpp").write_text(code)
    subprocess.run(
        [
            "c++",
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            str(path / "test.cpp"),
            "-o",
            str(path / "test"),
        ],
        check=True,
    )
    subprocess.run([str(path / "test")], check=True)
print("Production idle timer preserves active sync then resumes normal sleep: PASS")
