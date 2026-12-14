"""Embedded outlines retain byte identity, cmap and cache fingerprint after expansion."""
import hashlib
import importlib.util
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location('scalable_assets', ROOT / 'scripts/build_scalable_font_assets.py')
assets = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(assets)


class ScalableAssetsTest(unittest.TestCase):
    def test_generated_assets_expand_to_exact_authoritative_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'lib/EpdFont/scalableFonts'
            source.mkdir(parents=True)
            (root / 'lib/ScalableFont').mkdir(parents=True)
            original = ROOT / 'lib/EpdFont/scalableFonts'
            for p in original.iterdir():
                if p.is_file():
                    (source / p.name).write_bytes(p.read_bytes())
            assets.generate(root)
            text = (root / 'lib/ScalableFont/ScalableAssets.generated.h').read_text()
            identity = hashlib.sha256()
            saved = 0
            for filename in (source / 'manifest.txt').read_text().splitlines():
                raw = (source / filename).read_bytes()
                identity.update(filename.encode())
                identity.update(raw)
                name = Path(filename).stem
                match = re.search(r'uint8_t ' + name + r'Outline\[\] = \{(.*?)\};', text, re.S)
                self.assertIsNotNone(match)
                stored = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', match[1]))
                if name == 'bitter_regular':
                    self.assertIn(f'BitterRegularBytes = {len(raw)};', text)
                    self.assertEqual(zlib.decompress(stored, -15), raw)
                    packed = root / 'outline.deflate'
                    expanded = root / 'outline.ttf'
                    packed.write_bytes(stored)
                    harness = root / 'expand.cpp'
                    harness.write_text(r'''#include <InflateReader.h>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc, char** argv) {
  std::ifstream in(argv[1], std::ios::binary);
  std::vector<uint8_t> compressed{std::istreambuf_iterator<char>(in), {}};
  const size_t size = std::stoul(argv[3]);
  std::vector<uint8_t> output(size + 1);
  InflateReader reader;
  reader.init();
  reader.setSource(compressed.data(), compressed.size());
  if (!reader.readExact(output.data(), size)) return 1;
  std::ofstream out(argv[2], std::ios::binary);
  out.write(reinterpret_cast<const char*>(output.data()), size);
  // A complete but longer output and truncated input must both be rejected.
  reader.init(); reader.setSource(compressed.data(), compressed.size());
  if (reader.readExact(output.data(), size - 1)) return 2;
  reader.init(); reader.setSource(compressed.data(), compressed.size() - 1);
  if (reader.readExact(output.data(), size)) return 3;
}
''')
                    subprocess.run(['cc', '-I' + str(ROOT / 'lib/uzlib/src'), '-c',
                                    str(ROOT / 'lib/uzlib/src/tinflate.c'), '-o', str(root / 'inflate.o')], check=True)
                    subprocess.run(['cc', '-I' + str(ROOT / 'lib/uzlib/src'), '-c',
                                    str(ROOT / 'lib/uzlib/src/uzlib_checksums.c'), '-o', str(root / 'checksums.o')], check=True)
                    subprocess.run(['c++', '-std=c++17', '-I' + str(ROOT / 'lib/uzlib/src'),
                                    '-I' + str(ROOT / 'lib/InflateReader'), str(harness),
                                    str(ROOT / 'lib/InflateReader/InflateReader.cpp'), str(root / 'inflate.o'), str(root / 'checksums.o'),
                                    '-o', str(root / 'expand')], check=True)
                    subprocess.run([str(root / 'expand'), str(packed), str(expanded), str(len(raw))], check=True)
                    self.assertEqual(expanded.read_bytes(), raw)
                    saved += len(raw) - len(stored)
                else:
                    self.assertEqual(stored, raw)
            self.assertGreaterEqual(saved, 16 * 1024)
            self.assertIn('0x' + identity.hexdigest()[:8] + 'u', text)


if __name__ == '__main__':
    unittest.main()
