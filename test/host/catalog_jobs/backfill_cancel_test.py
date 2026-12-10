"""Compile the production native display backfill loop.

Opening Home settings during the startup refresh retires the admitted worker.
The backfill then stopped with "canceled or capacity exceeded" at error level,
which the emulator list checks report as a failure. A canceled backfill must
stop quietly, like every other worker step; only an exhausted bound logs.
"""

from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "src/booksync/server/bookorbit/LiveSweep.cpp").read_text()
start = source.index("bool LiveSync::backfill() {")
end = source.index("bool LiveSync::sweep() {", start)
code = r"""
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string_view>
unsigned errors = 0, saved = 0, remaining = 0, allowedSteps = 0;
#define LOG_ERR(...) (++errors)
template <class T> std::unique_ptr<T> makeUniqueNoThrow() { return std::make_unique<T>(); }
namespace storage {
enum class JournalResult { Ok, NotFound, Error };
struct JournalEntry { std::string_view document, payload, checkpoint; };
struct Index { static constexpr uint32_t MaxBooks = 2; };
struct NativeRecords {
  bool start() { return true; }
  JournalResult next(JournalEntry& e, char*, size_t) {
    if (!remaining) return JournalResult::NotFound;
    --remaining;
    e.document = "native-source";
    return JournalResult::Ok;
  }
};
struct Reading { uint32_t observedAt, page, pages, totalSeconds; bool hasStats, nativeOpen; };
struct LocalReading { bool save(int, int, const Reading&) { ++saved; return true; } };
}  // namespace storage
namespace reader {
struct Binding { int scope = 1, source = 0; };
struct OpenCapture { bool bound = true, inspection = false; Binding binding; };
struct Sample { uint32_t observedAt = 0, page = 1, pages = 2, totalSeconds = 0; bool hasStats = false, nativeOpen = false; };
struct Capture {
  static bool decodeOpen(std::string_view, OpenCapture&) { return true; }
  static bool decode(std::string_view, Sample&, bool&) { return true; }
};
}  // namespace reader
struct SyncOwner { static constexpr size_t ScratchBytes = 8; };
struct Scratch { char bytes[8]; char* data() { return bytes; } };
struct Scope { int scopeTokens() const { return 1; } };
struct LiveSync {
  Scope scope_;
  std::unique_ptr<Scratch> journalScratch_ = std::make_unique<Scratch>();
  static bool workerPermitted(void*) { return allowedSteps ? (--allowedSteps, true) : false; }
  bool backfill();
};
"""
code += source[start:end]
code += r"""
int main() {
  remaining = 3; allowedSteps = 100; errors = saved = 0;
  assert(LiveSync{}.backfill() && saved == 3 && !errors);  // finished journal
  remaining = 100; allowedSteps = 2; errors = saved = 0;
  assert(!LiveSync{}.backfill() && saved == 2);  // canceled by foreground navigation
  assert(!errors);
  remaining = 1000; allowedSteps = 1000; errors = saved = 0;
  assert(!LiveSync{}.backfill() && errors == 1);  // exhausted bound stays an error
}
"""
with tempfile.TemporaryDirectory(prefix="backfill-cancel-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")], check=True)
    subprocess.run([str(p / "test")], check=True)
print("Production backfill stops quietly when canceled and reports an exhausted bound: PASS")
