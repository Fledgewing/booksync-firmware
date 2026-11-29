#!/usr/bin/env python3
"""Actual Library/worker/native sync against the owned tools/e2e server.

BOOKSYNC_E2E_KIT points to the existing kit directory; BOOKSYNC_E2E_STATE to its
owned seeded state. The optional second-connector JSON is an owned fixture, not
an application credential input or checked-in artifact. No device is accessed.
"""
from pathlib import Path
import hashlib
import importlib.util
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import urllib.request

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('simulator', 'simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'):
    raise SystemExit('Unknown native profile')
kit_dir = Path(os.environ['BOOKSYNC_E2E_KIT'])
state_dir = Path(os.environ['BOOKSYNC_E2E_STATE'])
spec = importlib.util.spec_from_file_location('booksync_owned_faults', kit_dir / 'bofault.py')
faults = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = faults
spec.loader.exec_module(faults)
manifest = json.loads((state_dir / 'manifest.json').read_text())
ports = json.loads((state_dir / 'ports.json').read_text())
upstream = 'http://' + socket.gethostbyname('localhost') + ':' + str(ports['app'])
proxy = faults.serve(0, upstream)
origin = 'http://' + socket.gethostbyname('localhost') + ':' + str(proxy.server_port)
program = root / '.pio/build' / profile / 'program'
output = root / 'reports' / profile / 'library-sync'
output.mkdir(parents=True, exist_ok=True)
scratch = root / 'build/library-sync-e2e'
scratch.mkdir(parents=True, exist_ok=True)
run_dir = Path(tempfile.mkdtemp(prefix=profile + '-', dir=scratch))
user = manifest['kosync']['username']
key = hashlib.md5(manifest['kosync']['password'].encode()).hexdigest()
results = []


def native_bytes(sd):
    native = sd / '.crosspoint'
    return {p.relative_to(native).as_posix(): p.read_bytes() for p in native.rglob('*') if p.is_file()}


def seed(name, book=1):
    sd = run_dir / name
    sd.mkdir()
    shutil.copyfile(state_dir / 'library' / manifest['books'][book]['file'], sd / 'Synthetic.epub')
    (sd / 'LocalOnly.txt').write_text('Synthetic unmatched local source.\n')
    legacy = sd / '.crosspoint/retained'
    legacy.mkdir(parents=True)
    (legacy / 'opaque.bin').write_bytes(b'old-native-queue\0retained')
    return sd


def run(name, sd, mode='success', *, secret=None, account=None, cut=None, saved=False, code=0):
    before = len(proxy.state.entries)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CROSSPOINT_SIM_SD=sd.relative_to(run_dir).as_posix(),
               BOOKSYNC_LIBRARY_SYNC_SCENARIO=mode, BOOKSYNC_LIVE_ORIGIN=origin,
               BOOKSYNC_LIVE_USER=account or user, BOOKSYNC_LIVE_KEY=secret or key)
    for field in ('BOOKSYNC_LIBRARY_SYNC_PHASE_CUT', 'BOOKSYNC_LIBRARY_SYNC_CUT_AFTER_READ',
                  'BOOKSYNC_LIBRARY_SYNC_SAVED'):
        env.pop(field, None)
    if cut:
        env['BOOKSYNC_LIBRARY_SYNC_CUT_AFTER_READ'] = cut
    if saved:
        env['BOOKSYNC_LIBRARY_SYNC_SAVED'] = '1'
    result = subprocess.run([str(program)], cwd=run_dir, env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    clean = log.replace(origin, '[fixture]').replace(upstream, '[fixture]').replace(str(root), '[workspace]')
    clean = clean.replace(str(Path.home()), '[home]')
    clean = re.sub(r'\b(?:\d{1,3}\.){3}\d{1,3}\b', '[address]', clean)
    (output / (name + '.log')).write_text(clean)
    entries = proxy.state.entries[before:]
    (output / (name + '-requests.json')).write_text(json.dumps([{'method': e.get('method'), 'path': e['path'].split('?')[0], 'status': e.get('status')} for e in entries], indent=2) + '\n')
    if result.returncode != code or (code == 0 and 'BookSync Library sync scenario PASS' not in log):
        raise AssertionError(f'{name} failed; see reports/{profile}/library-sync/{name}.log')
    entries = proxy.state.entries[before:]
    results.append({'name': name, 'exit': result.returncode, 'requests': len(entries)})
    return entries


def remote_bookmark():
    # A new-sidecar exchange is a bounded read-back; it supplies no changes and
    # cannot infer deletions. Assert actual server storage, not just HTTP traffic.
    payload = {'deviceId': 'booksync-library-proof', 'deviceModel': 'BookSync', 'pluginVersion': 'booksync-fw-1',
               'books': [{'hash': manifest['books'][1]['hash'], 'keys': [], 'keysComplete': True,
                          'sidecarState': 'new', 'changes': []}]}
    request = urllib.request.Request(upstream + '/api/v1/koreader/plugin/bookmarks/exchange',
                                     data=json.dumps(payload).encode(),
                                     headers={'Content-Type': 'application/json', 'x-auth-user': user, 'x-auth-key': key})
    with urllib.request.urlopen(request, timeout=15) as reply:
        response = json.load(reply)
    rows = [row for group in response.get('results', []) for row in group.get('toApply', {}).get('add', [])]
    if not any(row.get('title') == 'Synthetic passage' for row in rows):
        raise AssertionError('Captured native bookmark did not reach server storage')


try:
    sd = seed('main')
    first = run('first-sync', sd)
    paths = {entry['path'] for entry in first}
    for route in ('match-check', 'annotations/exchange', 'bookmarks/exchange', 'book-states'):
        if not any(path.endswith('/' + route) for path in paths):
            raise AssertionError('First sync omitted a real phase transport')
    if not any('/syncs/progress/' in path for path in paths):
        raise AssertionError('First sync omitted position fetch')
    original = native_bytes(sd)
    proxy.state.set_rules([{'match': {}, 'action': 'drop'}])
    run('offline-saved-catalog', sd, 'offline', saved=True)
    if native_bytes(sd) != original:
        raise AssertionError('Offline run changed native bytes')
    proxy.state.set_rules([])
    auth = run('auth-expiry', sd, 'auth', secret='0' * 32, saved=True)
    if not any(entry.get('status') in (401, 403) for entry in auth):
        raise AssertionError('Server did not reject expired credentials')
    if native_bytes(sd) != original:
        raise AssertionError('Authentication rejection changed native bytes')
    run('auth-restored', sd, saved=True)
    read = run('native-read-and-bookmark', sd, 'read', saved=True)
    if not any(entry['path'].endswith('/page-stats') for entry in read):
        raise AssertionError('Closed native page event never reached the real statistics endpoint')
    remote_bookmark()
    second = os.environ.get('BOOKSYNC_E2E_SECOND_CONNECTOR')
    if second:
        connector = json.loads(Path(second).read_text())
        other = run('account-b', sd, account=connector['username'],
            secret=hashlib.md5(connector['password'].encode()).hexdigest())
        if any(entry['path'].endswith('/page-stats') for entry in other):
            raise AssertionError('Prior-account native reading was uploaded under the new account')
        run('account-a-restored', sd, saved=True)
    unknown = seed('unknown-clock', 10)
    unknown_read = run('unknown-clock-read', unknown, 'read-unknown-clock')
    unknown_restart = run('unknown-clock-restart', unknown, saved=True)
    if any(entry['path'].endswith('/page-stats') for entry in unknown_read + unknown_restart):
        raise AssertionError('Unknown native clock was treated as upload evidence')
    for index, point in enumerate(('return-0', 'ack-0', 'ack-1', 'ack-2', 'return-3', 'ack-3', 'ack-4')):
        cut_sd = seed('power-' + point, 2 + index)
        run('power-' + point, cut_sd, 'read', cut=point, code=86)
        before = native_bytes(cut_sd)
        resumed = run('resume-' + point, cut_sd, 'offline' if point == 'return-3' else 'success', saved=True)
        if point == 'return-3' and any(entry['path'].endswith('/book-states') for entry in resumed):
            raise AssertionError('Uncertain state mutation was replayed')
        # Sync application may add matching native rows, but existing opaque
        # unrelated data must survive every abrupt process loss unchanged.
        after = native_bytes(cut_sd)
        sentinel = 'retained/opaque.bin'
        if after.get(sentinel) != before[sentinel]:
            raise AssertionError('Power-cut recovery lost unrelated native data')
    (output / 'result.json').write_text(json.dumps({'profile': profile, 'cases': results,
                                                  'count': len(results), 'server': 'owned tools/e2e'}, indent=2) + '\n')
    print(f'BookSync Library E2E: {len(results)} cases passed ({profile})')
finally:
    proxy.shutdown()
    proxy.server_close()
