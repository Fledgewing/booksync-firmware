"""Execute the native numeral adapter and inspect the actual generated owl pixels."""
from pathlib import Path
import os
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class WidgetArtworkTest(unittest.TestCase):
    def test_native_numeral_size_and_caption_advance(self):
        source = (ROOT / 'src/booksync/system/Bootstrap.cpp').read_text()
        method = re.search(r'  int paintStatsNumber\(.*?\n  }', source, re.S)[0]
        # Execute the production adapter. The recorder deliberately gives bold
        # and regular different advances, so a detached unit cannot pass.
        harness = r'''
#include <algorithm>
#include <cassert>
constexpr int BOOKSYNC_BODY_FONT_ID = 18;
namespace EpdFontFamily { enum Style { REGULAR, BOLD }; }
struct Recorder {
  int scale = 0; bool bold = false;
  struct Renderer {
    int getTextWidth(int, const char*, EpdFontFamily::Style style) const {
      return style == EpdFontFamily::BOLD ? 30 : 20;
    }
  } renderer;
  void paintStatText(int, int, int, const char*, int, int s, bool b) const {
    auto& self = const_cast<Recorder&>(*this); self.scale = s; self.bold = b;
  }
METHOD
};
int main() {
  Recorder r;
  assert(r.paintStatsNumber(31, 0, 0, "18", 150, 108) == 51);
  assert(r.scale == 441 && r.bold);
  assert(r.paintStatsNumber(30, 0, 0, "5", 150, 108) == 50);
  assert(r.scale == 427 && r.bold);
  assert(r.paintStatsNumber(31, 0, 0, "123456", 20, 108) == 20);
  assert(r.paintStatsNumber(30, 0, 0, "5", 150, 54) == 24);
  assert(r.scale == 213);
}
'''.replace('METHOD', method)
        with tempfile.TemporaryDirectory() as d:
            cpp, exe = Path(d) / 'adapter.cpp', Path(d) / 'adapter'
            cpp.write_text(harness)
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', str(cpp), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
        self.assertEqual(source.count('paintStatsNumber(31,'), 3, 'Pinned CSS uses 31px for Goal, Forecast and Streak')

    def test_owl_vertical_sides_eyes_and_mouth_have_full_strokes(self):
        header = (ROOT / 'src/components/icons/widgetIcons.h').read_text()
        data = re.search(r'icon_buddy_owl_46_bits\[\] = \{(.*?)\}', header)[1]
        bitmap = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', data))
        def black(x, y):
            return not bitmap[y * 6 + x // 8] & (0x80 >> (x % 8))
        # Centre scanline crosses both near-vertical sides, away from eyes.
        for left, right in [(0, 12), (33, 46)]:
            self.assertGreaterEqual(sum(black(x, 24) for x in range(left, right)), 3)
        self.assertGreaterEqual(sum(black(14, y) for y in range(15, 24)), 3)
        self.assertGreaterEqual(sum(black(x, 28) for x in range(15, 30)), 3)
        source = (ROOT / 'src/booksync/system/Bootstrap.cpp').read_text()
        self.assertIn('paintWidgetIcon(icon_buddy_owl_46,', source)


if __name__ == '__main__':
    unittest.main()
