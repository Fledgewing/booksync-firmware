#!/usr/bin/env python3
"""Regression: each approved X4 specimen has both real profile counterparts."""
import json
from pathlib import Path
root=Path(__file__).resolve().parents[2]
spec=json.loads((root/'tools/parity/pr125-rows.json').read_text())
assert len(spec['rows'])==202
assert len({r['id'] for r in spec['rows']})==202
for row in spec['rows']:
    if row['id'].startswith('f40w/'):
        assert 'pro' in row['after'] and 'classic' in row['after'], row['id']
        assert 'x4-classic-simulator/' in row['after']['classic']['path'], row['id']
        assert 'x4-pro-simulator/' not in row['after']['classic']['path'], row['id']
for state in ['main','empty','off','unsupported','stale','oversize']:
    row=next(r for r in spec['rows'] if r['id']=='f40w/booklist/'+state)
    assert '/smart-scope-classic/' in row['after']['classic']['path']
for row in spec['rows']:
    if row['id'].startswith('f40w/recommended/'):
        assert row['after']['classic']['path'].endswith('-recommended-focused.pgm'),row['id']
for row in spec['rows']:
    if row['id'].startswith('f40w/light/'):
        assert row['after']['classic']['path'].endswith('-light-focused.pgm'),row['id']
print('202 rows: every X4 specimen has a mapped real Classic counterpart')
