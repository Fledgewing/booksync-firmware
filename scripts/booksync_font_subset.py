#!/usr/bin/env python3
"""Derive BookSync's role subset from all supported UI copy, never reader text."""
import argparse
import json
from pathlib import Path
import importlib.util

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / 'lib/EpdFont/scripts/booksync-ui-codepoints.json'
_SPEC = importlib.util.spec_from_file_location('ui_copy', ROOT / 'scripts/gen_i18n.py')
_COPY = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(_COPY)
# Printable ASCII covers dynamic titles, formatted numbers, URLs and PINs.
# Symbols used by the approved mockups, including controller-drawn shapes.
SYMBOLS = 'δ●◐○↻›‹…·≈—–×↑↓←→⚠✓✕⋯▸▾▴'

def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for item in value.values():
            yield from strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from strings(item)

def required_codepoints():
    result = set(range(0x20, 0x7f)) | set(map(ord, SYMBOLS))
    for path in sorted((ROOT / 'lib/I18n/translations').glob('*.yaml')):
        for text in strings(_COPY.parse_yaml_file(str(path))):
            result.update(map(ord, text))
    for text in strings(json.loads((ROOT / 'lib/I18n/languages.json').read_text())):
        result.update(map(ord, text))
    return sorted(result)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true')
    parser.add_argument('--manifest', type=Path, default=MANIFEST)
    args = parser.parse_args()
    expected = {'schema': 1, 'codepoints': required_codepoints()}
    if args.write:
        args.manifest.write_text(json.dumps(expected, indent=2) + '\n')
    actual = json.loads(args.manifest.read_text())
    missing = set(expected['codepoints']) - set(actual['codepoints'])
    if missing:
        parser.error('UI copy uses missing subset characters: ' + ', '.join(f'U+{cp:04X}' for cp in sorted(missing)) + '; regenerate with --write')
    print(f'UI copy coverage PASS: {len(expected["codepoints"])} codepoints, all supported copy tables')

if __name__ == '__main__':
    main()
