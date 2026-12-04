#!/usr/bin/env python3
"""Export real Library bridge encoder bodies for the plugin's fixture consumer."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'test/host/kindle/runtime'))
from literal import decode

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary', type=Path, required=True, help='built ReaderLibraryTest executable')
parser.add_argument('--plugin-worktree', type=Path, required=True)
parser.add_argument('--product', required=True)
parser.add_argument('--out', type=Path, default=ROOT / 'test/fixtures/kindle-library-ops')
args = parser.parse_args()
contract = args.plugin_worktree / 'docs/kindle/library-ops.md'
# Read the live document immediately before invoking the real encoder. The
# independent plugin worker may update it; a changed input aborts publication.
contract_bytes = contract.read_bytes()
digest = hashlib.sha256(contract_bytes).hexdigest()
inventory, section = [], ''
for line in contract_bytes.decode().splitlines():
    if line.startswith('## Exact'):
        break
    if line.startswith('### '):
        section = line[4:]
    match = re.match(r'\| `([^`]+)` \| (BASIC|LATER|N/A-on-Kindle) \|', line)
    if match:
        inventory.append(dict(layer=section, op=match[1], phase=match[2]))
extension_text = contract_bytes.decode().split('## Kindle private connection extension', 1)[1]
extensions = [dict(layer='Kindle runtime', op=op, phase=phase)
              for op, phase in re.findall(r'\| `([^`]+)` \| (BASIC) \|', extension_text)]
assert {row['op'] for row in extensions} == {'network.status', 'network.pair'}
assert len(inventory) == 178
assert sum(row['phase'] == 'BASIC' for row in inventory) == 65
args.out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='encoder-', dir=args.out.parent) as temporary:
    stage = Path(temporary)
    subprocess.run([str(args.binary.resolve()), '--fixtures', str(stage)], check=True,
                   env=dict(os.environ, BOOKSYNC_KINDLE_CONTRACT=str(contract.resolve())))
    assert contract.read_bytes() == contract_bytes, 'Live contract changed; regenerate against its new version'
    cases = []
    for request_file in sorted(stage.glob('*.request.json')):
        name = request_file.name.removesuffix('.request.json')
        request = json.loads(request_file.read_text())
        response = (stage / (name + '.response.bin')).read_bytes()
        if request['kind'] == 'read':
            count = struct.unpack_from('<H', response)[0]
            offset, expected = 2, []
            for _ in range(count):
                size = struct.unpack_from('<I', response, offset)[0]
                offset += 4
                expected.append(decode(response[offset:offset + size]))
                offset += size
            assert offset == len(response)
        else:
            expected = decode(response)
        cases.append(dict(name=name, request=request, response_hex=response.hex(), expect=expected))
    head = subprocess.check_output(['git', '-C', str(args.plugin_worktree), 'rev-parse', 'HEAD'], text=True).strip()
    export = dict(schema=1, origin='daemon', product=args.product, contract_sha256=digest,
                  plugin_source_sha=head, cases=cases)
    (stage / 'library-ops.json').write_text(json.dumps(export, ensure_ascii=False, indent=2) + '\n')
    (stage / 'inventory.json').write_text(json.dumps(dict(contract_sha256=digest, operations=inventory, extensions=extensions), indent=2) + '\n')
    # Exercise the actual plugin adapter and its literal decoder, not a second
    # implementation of the production consumer.
    subprocess.run(['luajit', str(args.plugin_worktree / 'android/koreader/test/test_kindle_fixtures.lua'),
                    str(stage / 'library-ops.json')], check=True)
    generated = sorted(p.name for p in stage.iterdir())
    ownership = args.out / 'generated-files.json'
    if ownership.exists():
        for name in json.loads(ownership.read_text()):
            assert Path(name).name == name
            (args.out / name).unlink(missing_ok=True)
    for source in stage.iterdir():
        shutil.copyfile(source, args.out / source.name)
    ownership.write_text(json.dumps(generated, indent=2) + '\n')
    # Compatibility path requested by the plugin worker; the tracked canonical
    # copy remains in test/fixtures/kindle-library-ops.
    report = ROOT / 'reports/kindle/library-ops.json'
    report.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.out / 'library-ops.json', report)
print(f'{len(cases)} real-encoder cases; contract SHA-256 {digest}')
