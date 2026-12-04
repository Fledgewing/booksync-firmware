#!/usr/bin/env python3
"""Installer/uninstaller preservation test in a disposable offline local image.

The mount probe and executables are explicit fakes; this tests file ownership,
replacement, manifest removal and reading-data preservation, not a Kindle mount,
ABI, Tailscale execution or device compatibility.
"""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
with tempfile.TemporaryDirectory(prefix='booksync-bundle-test-', dir=Path.home() / 'booksync-review/build') as temporary:
    fixture = Path(temporary)
    bundle = fixture / 'bundle'
    for relative in ('bin', 'certs', 'plugin/orbit.koplugin/kindle'):
        (bundle / relative).mkdir(parents=True)
    for name in ('install.sh', 'uninstall.sh', 'supervisor.sh'):
        shutil.copyfile(ROOT / 'host/kindle/bundle' / name, bundle / name)
    for name in ('booksyncd', 'tailscaled', 'tailscale'):
        path = bundle / 'bin' / name
        path.write_text('#!/bin/sh\nexit 0\n')
        path.chmod(0o755)
    (bundle / 'certs/roots.pem').write_text('synthetic roots for a non-network test\n')
    (bundle / 'plugin/orbit.koplugin/main.lua').write_text('-- synthetic loader\n')
    (bundle / 'plugin/orbit.koplugin/kindle/native.lua').write_text('-- synthetic native port\n')
    (bundle / 'PLUGIN_FILES').write_text('main.lua\nkindle/native.lua\n')
    files = sorted(path for path in bundle.rglob('*') if path.is_file())
    (bundle / 'SHA256SUMS').write_text(''.join(hashlib.sha256(path.read_bytes()).hexdigest() + '  ' + str(path.relative_to(bundle)) + '\n' for path in files))
    tools = fixture / 'tools'
    tools.mkdir()
    (tools / 'awk').write_text('''#!/bin/sh
if [ "$1" = '$2=="/var/local" {print $3}' ]; then printf 'ext4\\n'; else exec /usr/bin/awk "$@"; fi
''')
    (tools / 'awk').chmod(0o755)
    (fixture / 'identity').write_bytes(b'synthetic-identity')
    (fixture / 'run.sh').write_text('''#!/bin/sh
set -eu
export PATH=/fixture/tools:$PATH
mkdir -p /mnt/us/koreader/plugins/orbit.koplugin /mnt/us/koreader/settings /mnt/us/documents/BookSync/book.sdr /var/local/booksync
chmod 700 /var/local/booksync
printf old-code > /mnt/us/koreader/plugins/orbit.koplugin/old.lua
printf reader-setting > /mnt/us/koreader/settings/reader.lua
printf book-content > /mnt/us/documents/BookSync/book.epub
printf reading-position > /mnt/us/documents/BookSync/book.sdr/metadata.lua
printf pending-intent > /var/local/booksync/progress
sh /mnt/us/booksync-r1/install.sh /fixture/identity
printf user-content > /mnt/us/koreader/plugins/orbit.koplugin/user-note
sh /mnt/us/booksync-r1/uninstall.sh
test "$(cat /mnt/us/koreader/plugins/orbit.koplugin/old.lua)" = old-code
test "$(cat /mnt/us/koreader/plugins/orbit.koplugin.booksync-kept/user-note)" = user-content
test "$(cat /mnt/us/koreader/settings/reader.lua)" = reader-setting
test "$(cat /mnt/us/documents/BookSync/book.epub)" = book-content
test "$(cat /mnt/us/documents/BookSync/book.sdr/metadata.lua)" = reading-position
test "$(cat /var/local/booksync/progress)" = pending-intent
test ! -e /var/local/booksync/runtime/booksync-supervisor
''')
    subprocess.run(['docker', 'run', '--rm', '--pull=never', '--network=none',
                    '-v', str(fixture) + ':/fixture:ro',
                    '-v', str(bundle) + ':/mnt/us/booksync-r1:ro',
                    'golang:1.27', '/bin/sh', '/fixture/run.sh'],
                   env=dict(os.environ, DOCKER_CONTEXT='colima'), check=True)
print('offline container install/uninstall preserves books, sidecars, reader settings, pending intent and unknown plugin files')
