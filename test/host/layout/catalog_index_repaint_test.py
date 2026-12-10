#!/usr/bin/env python3
"""Compile the production Library list's index-progress repaint rule.

A ready list page never shows "Indexing n/m", so index progress must not
repaint it: each repaint holds the render lock for a whole e-ink refresh, and
the list loop that samples touch cannot run, so a swipe started then was lost.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[3]
library = (root / 'src/booksync/system/CatalogScreen.cpp').read_text()
start = library.index('      const auto preparation = library_.catalogPreparation();\n      const auto bucket')
end = library.index('      if (listTimingPending_ && !listQueryMs_', start)
rule = library[start:end]
code = r'''
#include <cassert>
#include <cstdint>
struct Preparation { bool preparingCatalog = false; uint32_t preparedBooks = 0, preparationBooks = 0; };
struct Library { Preparation value; Preparation catalogPreparation() const { return value; } };
struct CatalogSurface {
  enum class State { Loading, Ready };
  State state = State::Loading;
  State catalogState() const { return state; }
};
struct Screen {
  Library library_;
  CatalogSurface surface;
  CatalogSurface* catalog_ = &surface;
  uint32_t preparationBucket_ = UINT32_MAX;
  bool step() {
    bool update = false;
''' + rule + r'''
    return update;
  }
};
int main() {
  Screen s;
  s.library_.value = {true, 0, 10020};
  assert(s.step());  // Loading shows Indexing 0/10020
  s.library_.value.preparedBooks = 2048;
  assert(s.step());  // Loading shows the next coarse step
  s.surface.state = CatalogSurface::State::Ready;
  s.library_.value.preparedBooks = 4096;
  assert(!s.step());  // a ready page has nothing new to paint
  s.library_.value = {};
  assert(!s.step());  // index finished under a ready page
  assert(s.preparationBucket_ == UINT32_MAX);
}
'''
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory)
    (path / 'test.cpp').write_text(code)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', str(path / 'test.cpp'), '-o', str(path / 'test')],
                   check=True)
    subprocess.run([str(path / 'test')], check=True)
