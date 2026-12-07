#!/usr/bin/env python3
"""Actual production catalog/resolver with OS-backed SD and capped C++ allocation.
--root permits the exact pre-fix worktree as a behavioral negative control.
"""
from pathlib import Path
import argparse, subprocess, tempfile, shutil, os, sys
HERE=Path(__file__).resolve().parent
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--root',type=Path,default=HERE.parents[2]);p.add_argument('--resume',action='store_true');p.add_argument('--rejected-stage',action='store_true')
p.add_argument('--join-source', type=Path)
p.add_argument('--budget',action='store_true');p.add_argument('--passes',type=int,default=3);p.add_argument('--cap',type=int,default=49152);p.add_argument('--books',type=int,default=10020)
a=p.parse_args();root=a.root.resolve()
s=(a.join_source or root/'src/booksync/server/bookorbit/LiveSync.cpp').read_text();start=s.index('struct LiveSync::CatalogFrame {');end=s.index('\n};',start)+3
frame=s[start:end].replace('struct LiveSync::CatalogFrame','struct CatalogFrame')
modern='CatalogCheckpoint checkpoint' in frame
code=(HERE/'RefreshBenchmark.cpp.in').read_text().replace('@FRAME@',frame)
if 'files(char* scratch, size_t capacity)' in frame:
 code=code.replace('owned->files()', 'owned->files(scratch.get(),6000)')
if 'enableRegistryHints' in (root/'src/booksync/server/bookorbit/MatchBindings.h').read_text():
 code=code.replace('  auto began=std::chrono::steady_clock::now();',
                   '  bindings->enableRegistryHints();assert(bindings->prepareRegistryHints());\n  auto began=std::chrono::steady_clock::now();')
sources=['server/bookorbit/Catalog.cpp','storage/ProjectionStore.cpp','storage/Index.cpp','storage/Identity.cpp',
 'storage/FilePublish.cpp','server/bookorbit/MatchBindings.cpp','storage/SourceFile.cpp','storage/SourceAuthority.cpp',
 'storage/SourcePaths.cpp','storage/LifecycleJournal.cpp','server/bookorbit/LifecycleMatch.cpp','reader/Capture.cpp','reader/CaptureBinding.cpp','reader/IdentityClaim.cpp','reader/PreparedCapture.cpp']
with tempfile.TemporaryDirectory(prefix='refresh-round4-') as t:
 t=Path(t);(t/'main.cpp').write_text(code);(t/'sd').mkdir()
 cmd=[os.environ.get('CXX', 'c++'),'-std=c++20','-O2','-Wno-deprecated-declarations','-ffunction-sections','-fdata-sections',('-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'),'-DREFRESH_CHECKPOINTS='+str(int(modern)),
      '-I'+str(HERE/'posix'),'-I'+str(root/'src'),'-I'+str(root/'lib/Memory'),str(t/'main.cpp'),
      *[str(root/'src/booksync'/s) for s in sources],'-o',str(t/'probe')]
 # SourceFile uses CommonCrypto from libSystem on macOS and EVP on Linux.
 if sys.platform != 'darwin':cmd += ['-lcrypto']
 subprocess.run(cmd,check=True)
 if os.environ.get('BOOKSYNC_KEEP_PROBE'):shutil.copy2(t/'probe',os.environ['BOOKSYNC_KEEP_PROBE'])
 subprocess.run([str(t/'probe'),str(t/'sd'),str(a.books),str(a.cap),str(a.passes),*(['resume'] if a.resume else ['rejected'] if a.rejected_stage else [])],check=True,env=dict(os.environ,**({'BOOKSYNC_REFRESH_BUDGET':'1'} if a.budget else {})))
 if os.environ.get('BOOKSYNC_KEEP_SD'):shutil.copytree(t/'sd',os.environ['BOOKSYNC_KEEP_SD'])
