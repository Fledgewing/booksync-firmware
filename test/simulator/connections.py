#!/usr/bin/env python3
"""Connections live Library/admission/worker regression with synthetic hardware."""
from pathlib import Path
import os
import subprocess
import sys
import struct
import zlib
import tempfile
import threading
import time
import json
from http.server import BaseHTTPRequestHandler, HTTPServer

root = Path(__file__).resolve().parents[2]
profile, output = sys.argv[1:3]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
output = Path(output).resolve()
output.mkdir(parents=True, exist_ok=True)
class Health(BaseHTTPRequestHandler):
    requests = []
    def log_message(self, *args):
        pass  # Do not print request values or headers.
    def do_GET(self):
        Health.requests.append((self.path, tuple(k.lower() for k in self.headers)))
        time.sleep(1.0)  # Keep the real borrower live while firmware checks retirement admission.
        self.send_response(302)
        self.send_header('Location', 'http://portal.invalid/sign-in')
        self.send_header('Content-Length', '0')
        self.end_headers()

server = HTTPServer(('127.0.0.1', 0), Health)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
with tempfile.TemporaryDirectory(prefix='booksync-connections-') as directory:
    sd = Path(directory) / 'fs_'
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               CROSSPOINT_SIM_SD=str(sd), BOOKSYNC_CONNECTIONS=str(output),
               BOOKSYNC_CONNECTIONS_LIBRARY_URL=f'http://127.0.0.1:{server.server_port}')
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                            cwd=directory, env=env, capture_output=True, text=True, timeout=120)
    server.shutdown()
    server.server_close()
    thread.join()
    log = result.stdout + result.stderr
    (output / 'scenario.log').write_text(log)
    # Canary inputs and public approval material must never reach diagnostics.
    if any(value in log for value in ('qwertyui', 'synthetic-not-a-secret', 'synthetic-health-only',
                                      'https://login.tailscale.com/a/synthetic-approval')):
        raise SystemExit(f'{profile}: private input or approval material reached diagnostics')
    # The firmware captures its actual 1-bit framebuffer as PGM. Package those
    # same pixels as portable PNGs using only the Python standard library.
    for pgm in output.glob('*.pgm'):
        magic, dimensions, maximum, pixels = pgm.read_bytes().split(b'\n', 3)
        assert magic == b'P5' and maximum == b'255'
        width, height = map(int, dimensions.split())
        assert len(pixels) == width * height
        def chunk(kind, data):
            return (struct.pack('>I', len(data)) + kind + data +
                    struct.pack('>I', zlib.crc32(kind + data)))
        rows = b''.join(b'\0' + pixels[y*width:(y+1)*width] for y in range(height))
        pgm.with_suffix('.png').write_bytes(
            b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))
    if result.returncode or 'Connections PASS:' not in log:
        raise SystemExit(f'{profile} failed ({result.returncode}): {output}/scenario.log')
    assert len(Health.requests) == 1, 'Only the configured Library health probe may issue HTTP'
    assert Health.requests[0][0] == '/api/v1/health'
    assert not any(k.startswith(('x-auth-', 'cf-access-')) or k == 'authorization' for k in Health.requests[0][1])
    (output / 'health-evidence.json').write_text(json.dumps({
        'requests': len(Health.requests), 'route': Health.requests[0][0],
        'redirect_followed': False, 'credential_headers_sent': False,
        'unconfigured_joins_skipped': True, 'source': 'local HTTP response through production adapter'
    }, indent=2) + '\n')
    for name in 'wifi-list wifi-empty wifi-scan wifi-hidden wifi-password wifi-joining wifi-save wifi-ready wifi-failed wifi-captive wifi-forget private-off pair-loading pair-scan pair-connected pair-failed pair-expired relay relay-regions relay-empty private-logout private-repair network-wait network-refused network-recover pair-checking pair-unapproved pair-no-wifi'.split():
        assert (output / (name + '.png')).is_file(), name
print(f'{profile}: Connections PASS')
