#!/usr/bin/env python3
"""F46c1 real phase HTTP probes; optional isolated tools/e2e server input.

BOOKSYNC_PHASE_ORIGIN/USER/KEY/HASH select an owned seeded E2E fixture. Without
those inputs CI uses a socket fixture, still linking production HAL/SDK framing.
These probes cover typed wire operations; F46c2 covers Library runtime ownership.
"""
from pathlib import Path
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('profile', choices=('host', 'simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'))
parser.add_argument('--program', type=Path)
parser.add_argument('--out', type=Path)
args = parser.parse_args()
profile = args.profile
if profile not in ('host', 'simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'):
    raise SystemExit('Unrecognized simulator profile')
out = Path(os.environ.get('BOOKSYNC_PHASE_OUT', root / 'reports' / ('host-phase' if profile == 'host' else profile)))
host_build = Path(os.environ.get('BOOKSYNC_HOST_BUILD', root / 'build/host'))
program = host_build / 'host/phase_http/BookSyncHostPhaseE2E' if profile == 'host' else root / '.pio/build' / profile / 'program'
if args.program:
    program = args.program.resolve()
if args.out:
    out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
external = bool(os.environ.get('BOOKSYNC_PHASE_ORIGIN'))
user = os.environ.get('BOOKSYNC_PHASE_USER', 'synthetic-user')
key = os.environ.get('BOOKSYNC_PHASE_KEY', '0123456789abcdef0123456789abcdef')
digest = os.environ.get('BOOKSYNC_PHASE_HASH', 'a' * 32)
state = {'mode': 'full', 'requests': [], 'mutations': 0, 'progress': None, 'status': 'reading', 'rating': None}

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def send(self, code, value, truncated=False):
        body = json.dumps(value).encode()
        self.send_response(code)
        self.send_header('Content-Length', str(len(body) + (7 if truncated else 0)))
        self.end_headers()
        self.wfile.write(body)
        if truncated:
            self.close_connection = True

    def result(self, fields):
        return {'results': [{'hash': digest, **fields}], 'unmatched': [], 'positionIncompatible': []}

    def request(self):
        state['requests'].append(self.path.split('?')[0])
        if state['mode'] == 'offline':
            self.close_connection = True
            self.connection.shutdown(socket.SHUT_RDWR)
            return
        if self.headers.get('x-auth-user') != user or self.headers.get('x-auth-key') != key:
            return self.send(401, {})
        size = int(self.headers.get('Content-Length', 0))
        if size > 4 * 1024 * 1024:
            return self.send(413, {})
        body = json.loads(self.rfile.read(size)) if size else {}
        path = self.path.split('?')[0]
        if '/plugin/' in path and self.command == 'POST':
            if body.get('pluginVersion') != 'booksync-fw-1' or not body.get('deviceId') or body.get('deviceModel') != 'BookSync':
                return self.send(400, {})
            if not body.get('books') or body['books'][0].get('hash') != digest:
                return self.send(400, {})
        if path.endswith('/match-check'):
            return self.send(201, {'matches': [{'hash': digest, 'bookId': 1, 'bookFileId': 1}]}, state['mode'] == 'truncated')
        if path.endswith('/page-stats'):
            events = body['books'][0]['events']
            if len(events) != 1 or events[0]['page'] != 0:
                return self.send(400, {})
            return self.send(201, self.result({'accepted': 1, 'duplicates': 0, 'watermark': events[0]['startTime']}))
        if path.endswith('/exchange-ack'):
            book = body['books'][0]
            if len(book.get('applied', [])) > 200 or len(book.get('deleted', [])) > 200:
                return self.send(400, {})
            return self.send(201, self.result({'acked': len(book.get('applied', [])) + len(book.get('deleted', []))}))
        if path.endswith('/exchange'):
            book = body['books'][0]
            if not isinstance(book.get('keys'), list) or not isinstance(book.get('keysComplete'), bool):
                return self.send(400, {})
            if '/bookmarks/' in path:
                row = {'serverId': 1, 'pos': '/raw/synthetic/place', 'title': 'Synthetic bookmark', 'pageno': 1}
            else:
                row = {'serverId': 1, 'version': 1, 'datetime': '2024-01-02 03:04:05', 'posFormat': 'xpointer',
                       'pos0': '/raw/synthetic/place', 'pos1': '/raw/synthetic/end', 'text': 'Synthetic passage', 'note': 'Retained note'}
            return self.send(201, self.result({'toApply': {'add': [row], 'edit': [], 'delete': []}, 'more': False}))
        if path.endswith('/book-states'):
            book = body['books'][0]
            if 'status' in book:
                state['mutations'] += 1
                state['status'] = book['status']
            return self.send(201, self.result({'statusSet': True, 'status': state['status'], 'statusUpdatedAt': '2024-01-03',
                                              'ratingSet': False, 'rating': None, 'reviewNoteSet': False, 'reviewNote': None}),
                             state['mode'] == 'drop-state')
        if '/syncs/progress' in path:
            if self.command == 'PUT':
                state['progress'] = body
            return self.send(200 if state['progress'] else 404, state['progress'] or {})
        if '/catalog/books/' in path:
            if path.endswith('/read-status'):
                state['status'] = body['status']
                return self.send(200, {'readStatus': state['status']})
            if path.endswith('/rating'):
                state['rating'] = body['rating']
                return self.send(200, {'rating': state['rating']})
            return self.send(200, {'id': 1, 'readStatus': state['status'], 'rating': state['rating']})
        return self.send(404, {})

    do_GET = request
    do_POST = request
    do_PUT = request

server = None
if external:
    origin = os.environ['BOOKSYNC_PHASE_ORIGIN']
else:
    server = ThreadingHTTPServer(('', 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    origin = 'http://' + socket.gethostbyname('localhost') + ':' + str(server.server_port)

try:
    modes = ('full', 'auth') if external else ('full', 'auth', 'offline', 'truncated', 'drop-state')
    for mode in modes:
        state['mode'] = mode
        state['requests'] = []
        state['mutations'] = 0
        with tempfile.TemporaryDirectory(prefix='booksync-phase-', dir=out) as temporary:
            directory = Path(temporary)
            sd = directory / 'card'
            sd.mkdir()
            env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CROSSPOINT_SIM_SD=str(sd),
                       BOOKSYNC_PHASE_HTTP_SCENARIO=mode, BOOKSYNC_PHASE_ORIGIN=origin,
                       BOOKSYNC_PHASE_USER=user, BOOKSYNC_PHASE_KEY=('0' * 32 if mode == 'auth' else key),
                       BOOKSYNC_PHASE_HASH=digest)
            result = subprocess.run([str(program)], cwd=directory, env=env,
                                    capture_output=True, text=True, timeout=120)
            log = result.stdout + result.stderr
            (out / f'phase-http-{mode}.log').write_text(log)
            if result.returncode or 'BookSync phase HTTP scenario PASS' not in log:
                raise SystemExit(f'Phase HTTP scenario failed: {profile} {mode}; see retained log')
            if not external:
                expected = 13 if mode == 'full' else 1 if mode in ('auth', 'offline', 'truncated') else 7
                if len(state['requests']) != expected:
                    raise SystemExit(f'Unexpected phase request count: {profile} {mode}')
                if mode == 'drop-state' and state['mutations'] != 1:
                    raise SystemExit('Uncertain state mutation was replayed')
    (out / ('phase-http-e2e.json' if external else 'phase-http.json')).write_text(json.dumps({
        'profile': profile, 'result': 'PASS', 'scenarios': len(modes),
        'transport': 'existing tools/e2e server' if external else 'socket fixture',
        'worker': 'sole SyncOwner token inside admitted network worker',
        'runtime': 'typed phase operations; Library registration belongs to F46c2',
        'memory': 'host values do not establish ESP32 heap or stack acceptance'
    }, indent=2) + '\n')
    print(f'BookSync phase HTTP {profile}: {len(modes)} real HTTP scenarios PASS')
finally:
    if server:
        server.shutdown()
        server.server_close()
