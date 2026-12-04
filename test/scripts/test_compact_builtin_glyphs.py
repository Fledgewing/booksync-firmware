"""Compare the production C++ decoder against every canonical BookSync and Inter UI glyph."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / 'lib/EpdFont/builtinFonts'
SPEC = importlib.util.spec_from_file_location('share', ROOT / 'lib/EpdFont/scripts/share_builtin_tables.py')
share = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(share)

class CompactGlyphTest(unittest.TestCase):
    def test_production_decoder_preserves_all_metrics_pixels_coverage_and_kerning(self):
        faces = sorted(FONTS / name for name in share.FACE_INCLUDE.findall(
            (FONTS / 'all_faces.h').read_text()) if name.startswith(('booksync_', 'inter_')))
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            share.generate(FONTS, tmp)
            source = ['#include <EpdFont.h>', '#include <cassert>', '#include <cstring>',
                      '#include <cstdio>', 'static_assert(sizeof(EpdGlyph)==16, "SD file ABI");',
                      'static_assert(sizeof(EpdCompactGlyphCache)<=80, "bounded static cache");',
                      'namespace original {']
            source += [f'#include "{p}"' for p in faces]
            source += ['}', 'namespace packed {', '#include "BuiltinFontTables.generated.h"',
                       '#include "BookSyncBitmapPools.generated.h"']
            source += [f'#include "{tmp/p.name}"' for p in faces]
            source += ['}', '''
void compare(const EpdFontData& a, const EpdFontData& b) {
  EpdFont old(&a), now(&b);
  assert(b.compactGlyphs && !b.glyph && !b.groups && !b.is2Bit);
  assert(a.advanceY==b.advanceY && a.ascender==b.ascender && a.descender==b.descender);
  assert(a.intervalCount==b.intervalCount);
  for (unsigned i=0; i<a.intervalCount; ++i) {
    auto interval=a.intervals[i];
    assert(interval.first==b.intervals[i].first && interval.last==b.intervals[i].last);
    for (uint32_t cp=interval.first; cp<=interval.last; ++cp) {
      const EpdGlyph expected=*old.findGlyph(cp);
      const EpdGlyph actual=*now.findGlyph(cp);
      assert(expected.width==actual.width && expected.height==actual.height);
      assert(expected.advanceX==actual.advanceX && expected.left==actual.left && expected.top==actual.top);
      assert(expected.dataLength==actual.dataLength);
      assert(!memcmp(a.bitmap+expected.dataOffset,b.bitmap+actual.dataOffset,actual.dataLength));
      // Every reachable pair, including sparse-zero kerning, retains exact fp4 values.
      for (unsigned j=0; j<a.intervalCount; ++j)
        for (uint32_t right=a.intervals[j].first; right<=a.intervals[j].last; ++right)
          assert(old.getKerning(cp,right)==now.getKerning(cp,right));
    }
  }
  for (uint32_t cp=0; cp<65536; ++cp) assert(old.hasCodepoint(cp)==now.hasCodepoint(cp));
  // Slots survive other-face queries and the next three distinct lookups.
  *b.compactGlyphs->cache = {};
  const auto base=a.intervals[0].first;
  const auto* first=now.findGlyph(base); const EpdGlyph saved=*first;
  for (unsigned cp=base+1; cp<=base+3 && cp<=a.intervals[0].last; ++cp) now.findGlyph(cp);
  assert(first->dataOffset==saved.dataOffset && first->advanceX==saved.advanceX);
  for (unsigned cp='A'; cp<='Z'; ++cp) old.findGlyph(cp);
  assert(first->dataOffset==saved.dataOffset);
}
int main() {
''']
            source += [f'  compare(original::{p.stem},packed::{p.stem});' for p in faces]
            source += [f'  std::puts("{len(faces)} faces: exact metrics, bitmap bytes, coverage, all kerning pairs PASS");', '}']
            (tmp/'check.cpp').write_text('\n'.join(source))
            for scalable in [0, 1]:
                binary=tmp/f'check{scalable}'
                compiled=subprocess.run(['c++','-std=c++17','-O2','-UNDEBUG',f'-DCROSSINK_SCALABLE_FONTS={scalable}',
                                '-I'+str(ROOT/'lib/EpdFont'),'-I'+str(ROOT/'lib/Utf8'),'-I'+str(tmp),
                                str(tmp/'check.cpp'),str(ROOT/'lib/EpdFont/EpdFont.cpp'),
                                str(ROOT/'lib/Utf8/Utf8.cpp'),'-o',str(binary)],capture_output=True,text=True)
                self.assertEqual(compiled.returncode, 0, compiled.stderr)
                result=subprocess.run([str(binary)],capture_output=True,text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn('PASS',result.stdout)
                print(result.stdout.strip())

    def test_generator_rejects_unrepresentable_record_without_truncation(self):
        text=(FONTS/'booksync_micro10_regular.h').read_text()
        pooled,_=share.pool_booksync_bitmaps({'booksync_micro10_regular.h':text})
        original=pooled['booksync_micro10_regular.h']
        match=share.GLYPH_ROW.search(share.GLYPHS.search(original)[2])
        values=list(map(int,match[1].split(',')));values[4]=128
        broken=original.replace(match[0],'{ '+', '.join(map(str,values))+' }',1)
        with self.assertRaisesRegex(ValueError,'Unrepresentable'):
            share.compact_booksync_glyphs({'booksync_micro10_regular.h':broken})

if __name__=='__main__': unittest.main()
