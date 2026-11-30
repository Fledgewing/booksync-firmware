#!/usr/bin/env python3
"""Real Account -> sync transport -> scoped projection -> Library -> UI proof.

Uses an already running, owned tools/e2e server. No SceneLibrary, wire-response
replacement, device access, or application credentials are used.
"""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.request

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'simulator-X3')
state = Path(os.environ['BOOKSYNC_E2E_STATE'])
manifest = json.loads((state / 'manifest.json').read_text())
ports = json.loads((state / 'ports.json').read_text())
origin = 'http://127.0.0.1:' + str(ports['app'])
user = manifest['kosync']['username']
key = hashlib.md5(manifest['kosync']['password'].encode()).hexdigest()
request = urllib.request.Request(origin + '/api/v1/koreader/plugin/catalog/dashboard',
    headers={'x-auth-user': user, 'x-auth-key': key})
with urllib.request.urlopen(request, timeout=60) as reply:
    summary = json.load(reply)
expected = dict(BOOKS=summary['totalBooks'], AUTHORS=summary['browseCounts']['authors'],
                SERIES=summary['browseCounts']['series'], COLLECTIONS=summary['browseCounts']['collections'], LINKED=1)
out = root / 'reports' / profile / 'live-catalog'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-live-catalog-') as directory:
    sd = Path(directory) / 'sd'
    sd.mkdir()
    shutil.copyfile(state / 'library' / manifest['books'][1]['file'], sd / 'Synthetic.epub')
    (sd / 'LocalOnly.txt').write_text('Unlinked local book.\n')
    (sd / '.crosspoint' / 'retained').mkdir(parents=True)
    (sd / '.crosspoint' / 'retained' / 'opaque.bin').write_bytes(b'Unrelated retained native bytes')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
        CROSSPOINT_SIM_SD='sd', CROSSINK_SIMULATOR_SMOKE_TEST='1',
        BOOKSYNC_LIBRARY_SYNC_SCENARIO='totals', BOOKSYNC_LIVE_ORIGIN=origin,
        BOOKSYNC_LIVE_USER=user, BOOKSYNC_LIVE_KEY=key, BOOKSYNC_LIVE_CATALOG_CAPTURES=str(out),
        BOOKSYNC_KIT_GEOMETRY=str(out / 'kit-geometry.txt'))
    env.update({'BOOKSYNC_EXPECT_' + k: str(v) for k, v in expected.items()})
    run = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                         env=env, capture_output=True, text=True, timeout=300)
    log = run.stdout + run.stderr
    for value in (manifest['kosync']['password'], key, origin, str(Path.home())):
        log = log.replace(value, '[redacted]')
    (out / 'live-catalog.log').write_text(log)
    if run.returncode or 'BookSync live catalog PASS' not in log:
        raise SystemExit(f'Live provider failed ({run.returncode}); see {out}/live-catalog.log')
    assert log.count('Live catalog Back PASS:') == 4
    labels = [x['label'] for x in json.loads((out / 'library.geometry.json').read_text())['texts']]
    for n in (expected['BOOKS'], expected['AUTHORS'], expected['SERIES']):
        assert str(n) in labels, (n, labels)
    assert not any('—' in s or 'Catalog not saved' in s for s in labels), labels
    # F36c uses the shared kit: its geometry contains measured ink, while this
    # diagnostic records the exact translated strings sent to the renderer.
    series = (out / 'series-group-context.kit.txt').read_text().splitlines()
    assert any(s.startswith('partial-count ') and '+ books' in s for s in series), series
    assert 'partial-state Some books not saved yet' in series
    assert not any('—' in s for s in series if s.startswith('partial-count '))
    (out / 'result.json').write_text(json.dumps({'provider': 'production offlineLibrary',
        'sync': 'real owned server transport and CatalogJobs', 'profile': profile,
        'totals': expected, 'back_routes': 4, 'shelves': 'real saved catalog sample and added-date ordering', 'device_access': False}, indent=2) + '\n')
    print(f'Live catalog {profile}: counts {expected}, partial labels and four Back routes PASS')
