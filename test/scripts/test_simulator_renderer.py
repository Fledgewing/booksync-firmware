#!/usr/bin/env python3
"""Execute the build-time SDL renderer repair with unavailable GPU acceleration."""
import ast
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
module = ast.parse((ROOT / 'tools/ci/simulator_build.py').read_text())
function = next(node for node in module.body if isinstance(node, ast.FunctionDef) and node.name == 'software_renderer_fallback')
namespace = {}
exec(compile(ast.Module(body=[function], type_ignores=[]), '<renderer repair>', 'exec'), namespace)
patch = namespace['software_renderer_fallback']
INITIALIZE = '  sdl_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);'


class RendererFallbackTest(unittest.TestCase):
    def test_missing_gpu_preserves_real_panel_renderer(self):
        harness = r'''
struct Renderer {} software, accelerated;
Renderer* sdl_renderer = nullptr;
int window = 1;
constexpr int SDL_RENDERER_ACCELERATED=2, SDL_RENDERER_SOFTWARE=1;
bool gpuAvailable = false;
Renderer* SDL_CreateRenderer(int, int, int flags) {
  return flags == SDL_RENDERER_SOFTWARE ? &software : gpuAvailable ? &accelerated : nullptr;
}
int main(int argc, char**) {
  gpuAvailable = argc > 1;
INITIALIZE
  return sdl_renderer == (gpuAvailable ? &accelerated : &software) ? 0 : 1;
}
'''
        with tempfile.TemporaryDirectory(prefix='sim-renderer-') as tmp:
            directory = Path(tmp)
            for name, initialize in [('before', INITIALIZE), ('after', patch(INITIALIZE))]:
                source = directory / (name + '.cpp')
                binary = directory / name
                source.write_text(harness.replace('INITIALIZE', initialize))
                subprocess.run([shutil.which('c++'), '-std=c++17', str(source), '-o', str(binary)], check=True)
                self.assertEqual(subprocess.run([str(binary)]).returncode, 1 if name == 'before' else 0)
                self.assertEqual(subprocess.run([str(binary), 'gpu']).returncode, 0)

    def test_idempotent_and_rejects_upstream_drift(self):
        fixed = patch(INITIALIZE)
        self.assertEqual(patch(fixed), fixed)
        with self.assertRaises(ValueError):
            patch('unreviewed renderer initialization')


if __name__ == '__main__':
    unittest.main()
