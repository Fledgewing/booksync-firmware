#!/usr/bin/env python3
"""Exercise the production quiet-pass policy: confirmations are not file rebinding."""
from pathlib import Path
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[3]
source = (root / 'src/booksync/server/bookorbit/LiveSync.cpp').read_text()
start = source.index('  const bool rebind =', source.index('bool LiveSync::catalog()'))
end = source.index('  // Directory enumeration', start)
policy = source[start:end]
code = r"""
#include <cassert>
#include <cstdint>
struct Frame { unsigned pass=1, confirmedAt=0; };
struct Copies { bool changed=false; bool bindingsChanged(){return changed;} };
struct Adapter { Copies* copies_=nullptr; };
struct Publication { unsigned confirmedChanges=0; };
struct Worker {
 Frame state; Adapter adapter_; Publication publication_; bool bindingsDirty_=false;
 unsigned walks=0, rebindings=0;
 bool catalog() { auto* frame=&state;
""" + policy + r"""
 ++walks; rebindings+=unsigned(rebind); return true;
 }
};
int main() {
 Worker w;
 assert(w.catalog() && !w.walks);
 w.publication_.confirmedChanges=1;
 assert(w.catalog() && w.walks==1 && !w.rebindings);
 assert(w.catalog() && w.walks==1);
 w.bindingsDirty_=true;
 assert(w.catalog() && w.walks==2 && w.rebindings==1);
 w.bindingsDirty_=false; Copies copies; w.adapter_.copies_=&copies;
 assert(w.catalog() && w.walks==2);
 copies.changed=true;
 assert(w.catalog() && w.walks==3 && w.rebindings==2);
 Worker first; first.state.pass=0;
 assert(first.catalog() && first.walks==1 && !first.rebindings);
}
"""
with tempfile.TemporaryDirectory(prefix='catalog-policy-') as directory:
    p = Path(directory)
    (p/'test.cpp').write_text(code)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
print('Production catalog policy: confirmed remote work refreshes without forcing all file bindings PASS')
