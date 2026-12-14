"""The freed framebuffer extent must come back as one free block; name survivors."""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
code = r'''
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include "LentRange.h"
using LentRange::Block;
using LentRange::Scan;
Scan scanOver(uintptr_t start, size_t bytes, std::initializer_list<Block> blocks) {
  Scan scan;
  scan.start = start;
  scan.end = start + bytes;
  const uint32_t words[4] = {0x11, 0x22, 0x33, 0x44};
  for (const auto& block : blocks) scan.visit(block, block.used ? words : nullptr);
  return scan;
}
int main() {
  // Session owners all freed: the extent merged with its free neighbours.
  auto whole = scanOver(0x1000, 0x800, {{0x0800, 0x400, true}, {0x0c00, 0x1000, false}, {0x1c00, 0x40, true}});
  assert(whole.wholeFree && whole.survivors == 0);
  // A 112-byte block left mid-extent splits it: named with its leading words.
  auto split = scanOver(0x1000, 0x800, {{0x0c00, 0x600, false}, {0x1200, 0x70, true}, {0x1270, 0x900, false}});
  assert(!split.wholeFree && split.survivors == 1);
  assert(split.listed[0].address == 0x1200 && split.listed[0].bytes == 0x70 && split.listed[0].words[0] == 0x11);
  // Blocks touching only the edges are outside the extent.
  auto edges = scanOver(0x1000, 0x800, {{0x0f00, 0x100, true}, {0x1000, 0x800, false}, {0x1800, 0x20, true}});
  assert(edges.wholeFree && edges.survivors == 0);
  // A survivor overlapping either edge counts; free space alone never proves it whole.
  auto head = scanOver(0x1000, 0x800, {{0x0f80, 0x100, true}, {0x1080, 0x780, false}});
  assert(!head.wholeFree && head.survivors == 1);
  // More survivors than listed: all counted, the first kListed named.
  Scan many;
  many.start = 0x1000;
  many.end = 0x3000;
  for (uintptr_t a = 0x1000; a < 0x3000; a += 0x100) many.visit({a, 0x80, true}, nullptr);
  assert(many.survivors == 32 && many.listed[Scan::kListed - 1].address == 0x1000 + 0x100 * (Scan::kListed - 1));
  // Host builds never lend: the return check is a no-op.
  LentRange::lend(reinterpret_cast<const uint8_t*>(0x1000), 0x800);
  assert(LentRange::verifyReturn());
}
'''
with tempfile.TemporaryDirectory(prefix="booksync-lent-range-") as temporary:
    folder = Path(temporary)
    (folder / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", "-I" + str(ROOT / "lib/hal"), str(folder / "test.cpp"),
                    str(ROOT / "lib/hal/LentRange.cpp"), "-o", str(folder / "test")], check=True)
    subprocess.run([str(folder / "test")], check=True)
print("PASS lent framebuffer extent: whole-free proof and named survivors")
