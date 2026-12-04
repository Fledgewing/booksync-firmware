"""Reproduce K1 syntax probes; no SDK stubs, downloads, or linkability claims."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
import subprocess
import sys
root = Path(__file__).resolve().parents[3]
files = sorted((root / 'src/booksync/services').rglob('*.cpp')) + sorted((root / 'src/booksync/storage').glob('*.cpp'))
includes = [root / p for p in ('host/kindle/platform', 'src', 'include', 'lib/Memory', 'lib/MemoryBudget')]
def probe(path):
    args = ['clang++', '-std=c++20', '-fno-exceptions', '-fsyntax-only', '-DBOOKSYNC_POSIX=1']
    args += [f'-I{p}' for p in includes]
    p = subprocess.run([*args, str(path)], capture_output=True, text=True)
    errors = [s.replace(str(root) + '/', '') for s in p.stderr.splitlines() if 'error:' in s]
    return {'file': str(path.relative_to(root)), 'compiles': p.returncode == 0, 'diagnostic': errors[0] if errors else ''}
with ThreadPoolExecutor(max_workers=4) as pool:
    result = list(pool.map(probe, files))
Path(sys.argv[1]).write_text(json.dumps(result, indent=2) + '\n')
print(f'{sum(r["compiles"] for r in result)}/{len(result)} translation units pass the POSIX syntax probe')
for r in result:
    if not r['compiles']:
        print(r['diagnostic'])
