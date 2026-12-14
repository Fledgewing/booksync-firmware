#!/usr/bin/env python3
"""Restrict owned CI to reviewed triggers, read access and immutable Actions."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
workflows = list((root / '.github/workflows').iterdir())
if [p.name for p in workflows] != ['check.yml']:
    raise SystemExit('only BookSync check.yml may run')
workflow = workflows[0].read_text()
expected_events = 'on:\n  pull_request:\n    branches: [main, dev/0.12-device]\n  push:\n    branches: [main, dev/0.12-device]\n\n'
if workflow.split('\non:\n', 1)[-1].split('permissions:', 1)[0] != expected_events[4:]:
    raise SystemExit('only the reviewed main/dev integration branches are allowed')
if workflow.count('branches: [main, dev/0.12-device]') != 2 or 'contents: read' not in workflow:
    raise SystemExit('reviewed integration branches and read-only workflow required')
if 'set -euo pipefail\n          python3 tools/ci/host.py 2>&1 | tee host.log' not in workflow:
    raise SystemExit('host failures must propagate through the log pipeline')
host_runner = (root / 'tools/ci/host.py').read_text()
if ('ccache' not in workflow.split('\n  build:', 1)[0] or 'path: ~/.cache/ccache' not in workflow
        or 'CMAKE_CXX_COMPILER_LAUNCHER=ccache' not in host_runner or "'-j', '2'" in host_runner):
    raise SystemExit('host build must restore its compiler cache and use every runner core')
if '--collect-baseline' in workflow or 'python3 tools/ci/measure.py "$BUILD_ENV"' not in workflow:
    raise SystemExit('CI must compare measurements against the committed baseline')
for path in [*workflows, root / '.github/actions/setup-platformio/action.yml']:
    text = path.read_text()
    if re.search(r'\bwrite\b|secrets\.|id-token:|(?m:^[ ]+permissions:)', text):
        raise SystemExit(f'publication credentials forbidden: {path.name}')
    for action in re.findall(r'uses:\s*(\S+)', text):
        if action.startswith('./') and action != './.github/actions/setup-platformio':
            raise SystemExit(f'unreviewed local Action: {action}')
        if not action.startswith('./') and not re.fullmatch(r'[^@]+@[0-9a-f]{40}', action):
            raise SystemExit(f'Action must be pinned: {action}')
    if text.count('actions/checkout@') != text.count('persist-credentials: false'):
        raise SystemExit('checkout must not persist credentials')
print('BookSync workflow supply-chain checks passed')
