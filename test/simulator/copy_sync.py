#!/usr/bin/env python3
"""F46d: actual Library replacement through the owned tools/e2e server.

Uses the retained native EPUB corpus; the server rewrites metadata without
changing the text. All credentials/origins remain in ignored owned fixtures.
"""
from pathlib import Path
import hashlib
import io
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import uuid
import zipfile
import zlib

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
kit_dir = Path(os.environ['BOOKSYNC_E2E_KIT'])
state = Path(os.environ['BOOKSYNC_E2E_STATE'])
sys.path.insert(0, str(kit_dir))
import kit
import bofault
manifest = json.loads((state / 'manifest.json').read_text())
ports = json.loads((state / 'ports.json').read_text())
upstream = 'http://' + socket.gethostbyname('localhost') + ':' + str(ports['app'])
proxy = bofault.serve(0, upstream)
origin = 'http://' + socket.gethostbyname('localhost') + ':' + str(proxy.server_port)
admin = kit.Admin(base=upstream, token=(state / 'admin-token').read_text().strip())
user = manifest['kosync']['username']
key = hashlib.md5(manifest['kosync']['password'].encode()).hexdigest()
program = root / '.pio/build' / profile / 'program'
out = root / 'reports' / profile / 'copy-sync'
out.mkdir(parents=True, exist_ok=True)
workspace = root / 'build/copy-sync-e2e'
workspace.mkdir(parents=True, exist_ok=True)
run_dir = Path(tempfile.mkdtemp(prefix=profile + '-', dir=workspace))
sd = run_dir / 'sd'
sd.mkdir()
book = '/Books/Synthetic.epub'
(sd / 'Books').mkdir()
source = root / 'test/epubs/test_reader_rendering_matrix.epub'
fixture_id = uuid.uuid4().hex
title = 'Synthetic copy ' + fixture_id
date_bits = bytes.fromhex(fixture_id[:12])
fixture_date = (1980 + date_bits[0] % 128, 1 + date_bits[1] % 12, 1 + date_bits[2] % 28,
                date_bits[3] % 24, date_bits[4] % 60, 2 * (date_bits[5] % 30))
buffer = io.BytesIO()
with zipfile.ZipFile(source) as old, zipfile.ZipFile(buffer, 'w') as new:
    for info in old.infolist():
        # Distinct valid ZIP headers prevent partial-digest alias collisions
        # across otherwise identical text fixtures from earlier profile runs.
        info.date_time = fixture_date
        data = old.read(info.filename)
        if info.filename.endswith('.opf'):
            data = re.sub(rb'(<dc:title[^>]*>).*?(</dc:title>)', lambda m: m[1] + title.encode() + m[2], data, flags=re.S)
        new.writestr(info, data)
original = buffer.getvalue()
(sd / book[1:]).write_bytes(original)
upload = run_dir / 'Synthetic.epub'
upload.write_bytes(original)
results = []

def native_bytes():
    return {p.relative_to(sd): p.read_bytes() for p in (sd / '.crosspoint').rglob('*') if p.is_file()}

def run(name, mode='copy', account=None, secret=None, native=False, cut=None, code=0):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CROSSPOINT_SIM_SD=sd.relative_to(run_dir).as_posix(),
               BOOKSYNC_LIVE_ORIGIN=origin, BOOKSYNC_LIVE_USER=account or user,
               BOOKSYNC_LIVE_KEY=secret or key, BOOKSYNC_LIBRARY_SYNC_BOOK=book)
    env.pop('BOOKSYNC_LIBRARY_COPY_CUT', None)
    if cut:
        env['BOOKSYNC_LIBRARY_COPY_CUT'] = cut
    if native:
        env.pop('BOOKSYNC_LIBRARY_SYNC_SCENARIO', None)
        env['BOOKSYNC_LOCATOR_SCENARIO'] = '1'
    else:
        env['BOOKSYNC_LIBRARY_SYNC_SCENARIO'] = mode
    before = len(proxy.state.entries)
    completed = subprocess.run([str(program)], cwd=run_dir, env=env, capture_output=True, text=True, timeout=120)
    log = completed.stdout + completed.stderr
    clean = log.replace(origin, '[fixture]').replace(upstream, '[fixture]').replace(str(root), '[workspace]')
    clean = clean.replace(str(Path.home()), '[home]')
    clean = re.sub(r'\b(?:\d{1,3}\.){3}\d{1,3}\b', '[address]', clean)
    (out / (name + '.log')).write_text(clean)
    marker = 'BookSync locator scenario PASS' if native else 'BookSync Library sync scenario PASS'
    assert completed.returncode == code and (code != 0 or marker in log), f'{name} failed: reports/{profile}/copy-sync/{name}.log'
    entries = proxy.state.entries[before:]
    results.append({'name': name, 'requests': len(entries)})
    return entries

try:
    admin.upload(manifest['library_id'], upload)
    deadline = time.monotonic() + 120
    while True:
        matches = [row for row in admin.books() if row.get('title') == title]
        if len(matches) == 1:
            remote = matches[0]
            break
        assert time.monotonic() < deadline, 'owned EPUB ingestion did not settle'
        time.sleep(.2)
    fixture = root / 'test/fixtures/legacy/sd/.crosspoint/epub_305419896'
    path_hash = 14695981039346656037
    for value in book.encode():
        path_hash = ((path_hash ^ value) * 1099511628211) & ((1 << 64) - 1)
    shutil.copytree(fixture, sd / f'.crosspoint/epub_{path_hash}')
    shutil.copyfile(fixture / 'progress.bin', sd / 'f08-anchor.bin')
    for folder in ('bookmarks', 'clippings'):
        shutil.copytree(fixture.parent / folder, sd / '.crosspoint' / folder)
        source_file = next((fixture.parent / folder).glob('*.bin'))
        shutil.copyfile(source_file, sd / '.crosspoint' / folder / f'epub_{zlib.crc32(book.encode())}.bin')
    (sd / '.crosspoint/opaque.bin').write_bytes(b'native-unknown\0preserved')
    run('initial-current')
    assert (sd / book[1:]).read_bytes() == original
    before = native_bytes()
    snapshot = run_dir / 'snapshot'
    shutil.copytree(sd, snapshot)
    response = admin.call('POST', f"/books/{remote['id']}/write-and-rename", {})
    assert response.get('write', {}).get('status') == 'success', 'owned metadata rewrite failed'
    assert kit.epub_hash(admin, remote['id']) != kit.partial_md5(original), 'metadata rewrite left old bytes'
    proxy.state.set_rules([{'match': {}, 'action': 'drop'}])
    run('offline-keeps-old', 'offline')
    assert (sd / book[1:]).read_bytes() == original and native_bytes() == before
    proxy.state.set_rules([])
    run('expired-keeps-old', 'auth', secret='0' * 32)
    assert (sd / book[1:]).read_bytes() == original and native_bytes() == before
    requests = run('live-replacement')
    assert any('/files/' in row['path'] and '/download' in row['path'] for row in requests), 'no live download'
    updated = (sd / book[1:]).read_bytes()
    assert updated != original and native_bytes() == before, 'replacement lost native bytes'
    assert not (sd / (book[1:] + '.bak')).exists(), 'verified backup not retired'
    repeat = run('restart-current')
    assert not any('/download' in row['path'] for row in repeat), 'current copy downloaded again'
    assert (sd / book[1:]).read_bytes() == updated and native_bytes() == before
    connector_path = os.environ.get('BOOKSYNC_E2E_SECOND_CONNECTOR')
    if connector_path:
        connector = json.loads(Path(connector_path).read_text())
        run('account-switch', account=connector['username'], secret=hashlib.md5(connector['password'].encode()).hexdigest())
        run('account-restored')
        assert (sd / book[1:]).read_bytes() == updated and native_bytes() == before
    run('native-reader-reflow-reopen', native=True)
    normal_sd = sd
    for point in ('backup', 'visible', 'linked'):
        sd = run_dir / ('power-' + point)
        shutil.copytree(snapshot, sd)
        run('power-' + point, cut=point, code=86)
        recovery = run('offline-boot-' + point, mode='copy-recovery')
        assert not recovery, 'offline filename recovery made a network request'
        assert (sd / book[1:]).read_bytes() in (original, updated), 'boot exposed incomplete EPUB'
        assert native_bytes() == before, 'boot recovery changed native bytes'
        if connector_path:
            other = run('other-account-' + point, account=connector['username'],
                secret=hashlib.md5(connector['password'].encode()).hexdigest())
            assert not any('/download' in row['path'] for row in other), 'foreign account resumed original copy'
        resumed = run('resume-' + point)
        assert (sd / book[1:]).read_bytes() == updated and native_bytes() == before
        assert not (sd / '.booksync/copy.journal').exists(), 'completed copy descriptor was not retired'
    sd = normal_sd
    (out / 'result.json').write_text(json.dumps({'profile': profile, 'count': len(results), 'cases': results,
        'oldSha256': hashlib.sha256(original).hexdigest(), 'newSha256': hashlib.sha256(updated).hexdigest()}, indent=2) + '\n')
    print(f'BookSync live copy E2E: {len(results)} cases passed ({profile})')
finally:
    proxy.shutdown()
    proxy.server_close()
