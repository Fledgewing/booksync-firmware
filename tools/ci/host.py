#!/usr/bin/env python3
"""Run retained host tests and activate F01 guards atomically when available."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
def run(*args):
    subprocess.run(args, cwd=root, check=True)

run(sys.executable, 'test/host/test_presentation_geometry.py')
run(sys.executable, 'tools/ci/test_size_report.py')
run(sys.executable, 'tools/ci/test_harness.py')
run(sys.executable, 'tools/ci/test_size.py')
run(sys.executable, 'tools/ci/check_workflow.py')
run(sys.executable, 'tools/test/test_emu012_host.py')
run(sys.executable, 'tools/test/test_emu012_identity_wait.py')
# Keep the same guard in CTest too; fail compiler/ABI regressions before the
# expensive complete host build instead of discovering them at its end.
run(sys.executable, 'test/host/queries/stack_contract.py', os.environ.get('CXX', 'c++'))
guards = [root / 'tools/test' / name for name in
          ('test-ui-boundary.py', 'test-server-boundary.py')]
if (root / 'module-layers.json').exists() or any(p.exists() for p in guards):
    if not all(p.is_file() for p in guards):
        raise SystemExit('F01 is partial: both boundary guards are required')
    for guard in guards:
        run(sys.executable, str(guard))
else:
    print('F01 not landed: boundary guards pending', flush=True)
run(sys.executable, 'scripts/gen_i18n.py', '--strip-unused')
# The suite compiles ~2,400 translation units but only ~775 distinct sources:
# each test executable rebuilds the shared storage/services/widget sources.
# ccache serves those repeats (and every unchanged unit on later CI runs from
# the restored cache), and the build uses every runner core instead of two.
configure = ['cmake', '-S', 'test', '-B', 'build/host', '-DPython3_EXECUTABLE=' + sys.executable]
if shutil.which('ccache'):
    configure += ['-DCMAKE_C_COMPILER_LAUNCHER=ccache', '-DCMAKE_CXX_COMPILER_LAUNCHER=ccache']
jobs = str(os.cpu_count() or 2)
run(*configure)
run('cmake', '--build', 'build/host', '-j', jobs)
# Explicitly run every widget executable; CTest test-name collisions must not
# conceal a failing widget case. The aggregate continues through all binaries.
run('cmake', '--build', 'build/host', '--target', 'booksync-widget-host-suite', '-j', jobs)
if shutil.which('ccache'):
    run('ccache', '--show-stats')
run('ctest', '--test-dir', 'build/host', '--output-on-failure')
