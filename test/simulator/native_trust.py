#!/usr/bin/env python3
"""F46b2c: real native trust bytes, host scopes and fresh-process reloads."""
from pathlib import Path
import hashlib
import json
import os
import re
import ssl
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'):
    raise SystemExit('Unrecognized simulator profile')
out = root / 'reports' / profile
out.mkdir(parents=True, exist_ok=True)
source = (root / 'src/booksync/server/bookorbit/TransportTrust.cpp').read_text()
literals = source.split('static const char roots[] =', 1)[1].split(';', 1)[0]
source = ''.join(json.loads(value) for value in re.findall(r'"(?:[^"\\]|\\.)*"', literals))
pems = [pem + '\n' for pem in re.findall(r'-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----', source, re.S)]
assert len(pems) == 2

def record(ordinal=0):
    der = ssl.PEM_cert_to_DER_cert(pems[ordinal])
    return ('orbify-server-trust 1\nsynthetic\n' + hashlib.sha256(der).hexdigest() + '\n' + pems[ordinal]).encode()

boots = 0
with tempfile.TemporaryDirectory(prefix='booksync-trust-', dir=out) as temporary:
    directory = Path(temporary)
    sd = directory / 'card'
    native = sd / '.crosspoint'
    native.mkdir(parents=True)
    retained = native / 'bookorbit-server-cert.txt'
    unrelated = native / 'untouched.bin'
    unrelated.write_bytes(b'unknown native bytes\0preserved')
    def run(label, expected, origin='https://synthetic', denied=False):
        global boots
        before = {p.name: p.read_bytes() for p in native.iterdir() if p.is_file()}
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CROSSPOINT_SIM_SD=str(sd),
                   BOOKSYNC_NATIVE_TRUST_EXPECT=expected, BOOKSYNC_NATIVE_TRUST_ORIGIN=origin)
        if denied:
            env['BOOKSYNC_NATIVE_TRUST_DENIED'] = '1'
        result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                                env=env, capture_output=True, text=True, timeout=60)
        log = result.stdout + result.stderr
        (out / f'native-trust-{label}.log').write_text(log)
        if result.returncode or 'BookSync retained trust scenario PASS' not in log:
            raise SystemExit(f'Retained trust scenario failed: {profile} {label}; see retained log')
        after = {p.name: p.read_bytes() for p in native.iterdir() if p.is_file()}
        if after != before:
            raise SystemExit('Trust selection changed native bytes')
        boots += 1
    run('missing', 'public')
    retained.write_bytes(record())
    run('match', 'retained')
    run('restart', 'retained')
    run('canonical', 'retained', 'HTTPS://SYNTHETIC.:44/api/v1')
    run('other-scope', 'public', 'https://other')
    run('account-return', 'retained')
    retained.write_bytes(record(1))
    run('replacement', 'retained')
    retained.write_bytes(b'damaged native decision')
    run('malformed', 'rejected')
    retained.write_bytes(record())
    run('revoked', 'public', denied=True)
    run('plain', 'public', 'http://synthetic')
    retained.unlink()
    run('removed', 'public')
(out / 'native-trust.json').write_text(json.dumps({'profile': profile, 'result': 'PASS', 'processes': boots,
    'native_bytes': 'unchanged on every boot', 'network': 'none; root selection only',
    'policy': 'public roots plus matching retained anchor; no insecure fallback or trust UI',
    'runtime_memory': 'host values do not establish device heap or task high-water'}, indent=2) + '\n')
print(f'BookSync retained trust {profile}: {boots} process boots PASS')
