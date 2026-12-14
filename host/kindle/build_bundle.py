#!/usr/bin/env python3
"""Create paired Kindle folders from local static builds and a committed plugin tree."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build-root', type=Path, required=True)
parser.add_argument('--build-suffix', default='-r1')
parser.add_argument('--toolchains', type=Path, required=True)
parser.add_argument('--plugin-worktree', type=Path, required=True)
parser.add_argument('--plugin-ref', default='HEAD', help='committed plugin revision to archive')
parser.add_argument('--out', type=Path, required=True)
parser.add_argument('--ca-file', type=Path, required=True)
args = parser.parse_args()
head = subprocess.check_output(['git', '-C', str(args.plugin_worktree), 'rev-parse', '--verify', args.plugin_ref + '^{commit}'], text=True).strip()
archive = subprocess.check_output(['git', '-C', str(args.plugin_worktree), 'archive', head,
                                   'android/koreader/orbit.koplugin'])
prefix = 'android/koreader/orbit.koplugin/'
plugin_files = {}
with tarfile.open(fileobj=io.BytesIO(archive), mode='r:') as tar:
    for member in tar:
        if member.isdir():
            continue
        assert member.isfile() and member.name.startswith(prefix)
        relative = member.name[len(prefix):]
        assert relative and not relative.startswith('/') and '..' not in Path(relative).parts
        plugin_files[relative] = tar.extractfile(member).read()
# Match the normal plugin packager's shared resources from the same commit.
for source, name in [('android/koreader/LICENSE', 'LICENSE'), ('shared/settings/schema.json', 'settings_schema.json'), ('shared/about/credits.json', 'about_credits.json'), ('shared/ui/battery.json', 'battery.json')]:
    plugin_files[name] = subprocess.check_output(['git', '-C', str(args.plugin_worktree), 'show', head + ':' + source])
assert 'main.lua' in plugin_files
# Normal paired-version stamping is done only in the output copy. Orbify is
# read-only; its committed source SHA and the exact changed file are recorded.
source_sha = {name: hashlib.sha256(body).hexdigest() for name, body in plugin_files.items()}
ready_loader = 'kindle/native.lua' in plugin_files and b'isKindle' in plugin_files['main.lua']
private_connection_ui = all(name in plugin_files for name in ('ko/private_connection.lua', 'ko/library_private_connection.lua'))
tailscale = args.toolchains / 'tailscale/tailscale_1.106.4_arm'
archive_path = args.toolchains / 'tailscale/tailscale_1.106.4_arm.tgz'
assert hashlib.sha256(archive_path.read_bytes()).hexdigest() == '6ecc5b5f00c904fb2d43c4cde328093e7fce112f3b4a844012d455dc4671550a'
contract_sha = hashlib.sha256((args.plugin_worktree / 'docs/kindle/library-ops.md').read_bytes()).hexdigest()
summary = []
for target in ('kindlehf', 'kindlepw2'):
    build = args.build_root / (target + args.build_suffix)
    report = json.loads((build / 'build.json').read_text())
    assert report['target'] == target and report['static']
    assert 'INTERP' not in (build / 'elf.txt').read_text()
    out = args.out / target
    out.mkdir(parents=True, exist_ok=True)
    # Rebuilding owns only files recorded by a previous bundle, never books or
    # other unrecorded content placed in the destination by the owner.
    old = out / 'BUNDLE_FILES.json'
    if old.exists():
        for relative in json.loads(old.read_text()):
            assert not Path(relative).is_absolute() and '..' not in Path(relative).parts
            path = out / relative
            if path.is_file() or path.is_symlink():
                path.unlink()
    for directory in ('bin', 'certs', 'plugin/orbit.koplugin'):
        (out / directory).mkdir(parents=True, exist_ok=True)
    shutil.copyfile(build / 'booksyncd', out / 'bin/booksyncd')
    for name in ('tailscale', 'tailscaled'):
        shutil.copyfile(tailscale / name, out / 'bin' / name)
    shutil.copyfile(args.ca_file, out / 'certs/roots.pem')
    stamped, count = re.subn(rb'local PATCH_VERSION = "[^"]+"',
                            ('local PATCH_VERSION = "' + report['product'] + '"').encode(),
                            plugin_files['main.lua'], count=1)
    assert count == 1
    for name, body in plugin_files.items():
        path = out / 'plugin/orbit.koplugin' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(stamped if name == 'main.lua' else body)
    (out / 'PLUGIN_FILES').write_text(''.join(name + '\n' for name in sorted(plugin_files)))
    for name in ('supervisor.sh', 'install.sh', 'uninstall.sh'):
        shutil.copyfile(ROOT / 'host/kindle/bundle' / name, out / name)
    if ready_loader and private_connection_ui:
        readiness = ('The copied commit includes the native Kindle loader and Private connection QR UI. '
                     'Device acceptance remains untested.')
    elif ready_loader:
        readiness = 'The copied commit includes the native Kindle loader; the Private connection UI is absent.'
    else:
        readiness = ('**This committed plugin snapshot has no native Kindle loader. '
                     'Do not install it; rebuild after the plugin integration is committed.**')
    for document in ('INSTALL.md', 'NOTES.md'):
        body = (ROOT / 'host/kindle/bundle' / document).read_text()
        for key, value in dict(TARGET=target, PLUGIN_SHA=head, PRODUCT=report['product'],
                               DAEMON_BYTES=str((out / 'bin/booksyncd').stat().st_size), READINESS=readiness).items():
            body = body.replace('@' + key + '@', value)
        (out / document).write_text(body)
    metadata = dict(schema=1, target=target, product=report['product'], plugin_source_sha=head,
                    plugin_archive_sha256=hashlib.sha256(archive).hexdigest(),
                    plugin_version_stamp='main.lua: PATCH_VERSION only', plugin_source_file_sha256=source_sha,
                    live_contract_sha256=contract_sha, native_plugin_loader=ready_loader, private_connection_ui=private_connection_ui,
                    daemon=report, tailscale='1.106.4', ca_sha256=hashlib.sha256(args.ca_file.read_bytes()).hexdigest(),
                    device_tested=False, qr_view_integration_verified=False)
    (out / 'BUILD.json').write_text(json.dumps(metadata, indent=2) + '\n')
    for path in (out / 'bin').iterdir():
        path.chmod(0o755)
    for name in ('supervisor.sh', 'install.sh', 'uninstall.sh'):
        (out / name).chmod(0o755)
    files = sorted(str(p.relative_to(out)) for p in out.rglob('*') if p.is_file()
                   and p.name not in ('SHA256SUMS', 'BUNDLE_FILES.json'))
    checksums = ''.join(hashlib.sha256((out / name).read_bytes()).hexdigest() + '  ' + name + '\n' for name in files)
    (out / 'SHA256SUMS').write_text(checksums)
    (out / 'BUNDLE_FILES.json').write_text(json.dumps(files + ['SHA256SUMS'], indent=2) + '\n')
    subprocess.run(['shasum', '-a', '256', '-c', 'SHA256SUMS'], cwd=out, check=True, stdout=subprocess.DEVNULL)
    summary.append(dict(target=target, path=str(out), bytes=sum(p.stat().st_size for p in out.rglob('*') if p.is_file()),
                        daemon_bytes=(out / 'bin/booksyncd').stat().st_size, plugin_sha=head,
                        native_plugin_loader=ready_loader))
print(json.dumps(summary, indent=2))
