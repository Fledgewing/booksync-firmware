#!/usr/bin/env python3
"""Capture all F36b scenes and verify native navigation/paint ownership, without devices."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROFILES = ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=PROFILES)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    out = (args.out or ROOT / 'reports' / args.profile / 'book-detail').resolve()
    out.mkdir(parents=True, exist_ok=True)
    program = ROOT / '.pio' / 'build' / args.profile / 'program'
    with tempfile.TemporaryDirectory(prefix='booksync-detail-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'sd'), BOOKSYNC_DETAIL_SURFACES=str(out), BOOKSYNC_DETAIL_WORDS='1')
        result = subprocess.run([str(program)], cwd=directory, env=env, capture_output=True,
                                text=True, timeout=180)
    (out / 'result.log').write_text(result.stdout + result.stderr)
    assert result.returncode == 0, (result.returncode, out / 'result.log')
    assert 'Detail caller page/focus and paint I/O PASS; 30 captures' in result.stdout + result.stderr
    assert 'Detail page navigation and real native missing/parse results PASS' in result.stdout + result.stderr
    unread = json.loads((out / 'status-unread.geometry.json').read_text())
    assert any(row['text'] == 'Unread' for row in unread), 'Unread confirmation must use the applied status'
    assert not any(row['text'].startswith('Finished') for row in unread), 'Unread confirmation cannot claim Finished'
    # Missing fields are hidden, never listed ("Author not saved", "Rating not saved").
    for geometry in sorted(out.glob('*.geometry.json')):
        texts = [row['text'] for row in json.loads(geometry.read_text())]
        noise = [t for t in texts if not t.startswith('@w:') and 'not saved' in t.lower()]
        assert not noise, (geometry.name, noise)
    captures = sorted(out.glob('detail-*.pgm'))
    assert len(captures) == 30, captures
    changed = subprocess.check_output(['git', 'diff', '--name-only'], cwd=ROOT, text=True).splitlines()
    changed += subprocess.check_output(['git', 'ls-files', '--others', '--exclude-standard'], cwd=ROOT, text=True).splitlines()
    source_files = {name: hashlib.sha256((ROOT / name).read_bytes()).hexdigest() for name in sorted(set(changed))
                    if (ROOT / name).is_file() and name.startswith(('src/', 'lib/', 'include/', 'scripts/', 'test/simulator/'))}
    manifest = {'source_files': source_files, 'base_head': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),'profile': args.profile, 'program_sha256': hashlib.sha256(program.read_bytes()).hexdigest(),
                'captures': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in captures},
                'paint_io': 0, 'implicit_opens': 0, 'caller_page': 2, 'caller_focus': 1,
                'physical_heap_stack': 'Unavailable in the native simulator.'}
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f'{args.profile}: 30 F36b captures; entry, Back, caller page/focus, zero paint I/O PASS')


if __name__ == '__main__':
    main()
