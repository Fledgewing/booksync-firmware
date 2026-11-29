#!/usr/bin/env python3
"""Check linked symbols and map objects for retired native network writers."""
from pathlib import Path
import argparse
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'test/host'))
from test_native_writers_retired import RETIRED, ARCHIVED


# The concrete F46 provider/workspace now retains the active annotation graph.
# Earlier budget-only roots must not keep the superseded allocating projector.
NATIVE_ANNOTATION_REQUIRED = (
    'booksync::server::AnnotationNativeSD::snapshot(',
    'booksync::server::AnnotationNativeSD::resolve(',
    'booksync::server::AnnotationNativeSD::archive(',
    'booksync::server::AnnotationNativeSD::known(',
    'booksync::server::AnnotationWorkspaceSD::begin(',
    'booksync::server::AnnotationWorkspaceSD::stage(',
    'booksync::server::AnnotationWorkspaceSD::apply(',
    'booksync::server::AnnotationWorkspaceSD::finish(',
    'booksync::server::AnnotationApplication::run(',
    'booksync::server::AnnotationReplica::prepare(',
    'booksync::server::AnnotationReplica::reject(',
    'booksync::server::NativeAnnotationLedger::prepare(',
    'booksync::reader::IdentityArchive::put(',
    'NativeBookmarkFile::apply(',
    'NativeClippingFile::apply(',
    'NativeClippingFile::retireDeletion(',
)


def annotation_projection_symbols(symbols):
    problems = ['missing concrete annotation path: ' + name
                for name in NATIVE_ANNOTATION_REQUIRED if name not in symbols]
    for name in ('booksync_annotation_application_link', 'booksync_annotation_workspace_link',
                 'booksync_native_annotation_storage_link', 'ClippingStore::applyProjection('):
        if name in symbols:
            problems.append('obsolete annotation projection linked: ' + name)
    return problems


def check(elf, nm='nm', map_path=None, environment=None):
    symbols = subprocess.check_output([str(nm), '-C', str(elf)], text=True)
    # Full native Settings is retained for Pro touch recovery, but must not be
    # rooted by BookSync's bounded button-profile Settings entry. Inspect live
    # demangled ELF symbols: maps also list discarded input sections.
    if environment in ('default', 'x4-classic') and re.search(
            r'\bSettingsActivity\b|\bActivityManager::goToSettings\(', symbols):
        raise RuntimeError('native Settings root linked into button image: ' + environment)
    if environment in ('default', 'x4-classic', 'x4-pro'):
        annotation = annotation_projection_symbols(symbols)
        if annotation:
            raise RuntimeError('; '.join(annotation))
    forbidden = sorted(set(m[0] for m in RETIRED.finditer(symbols)))
    if forbidden:
        raise RuntimeError('retired linked symbols: ' + ', '.join(forbidden))
    if map_path:
        mapping = Path(map_path).read_text()
        # Demangle the actual map: word-boundary regexes cannot recognize C++
        # identifiers embedded in Itanium length-prefixed symbol names.
        filt = str(nm).removesuffix('nm') + 'c++filt'
        demangled = subprocess.check_output([filt], input=mapping, text=True)
        writers = sorted(set(m[0] for m in RETIRED.finditer(demangled)))
        if writers:
            raise RuntimeError('retired writer symbols in map: ' + ', '.join(writers))
        import importlib.util
        spec = importlib.util.spec_from_file_location('home_map', ROOT / 'tools/test/test-home-map.py')
        home_map = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(home_map)
        homes = home_map.violations(symbols + '\n' + demangled)
        if homes:
            raise RuntimeError('native Home/catalog symbols: ' + ', '.join(homes))
        objects = [Path(p).name + '.o' for p in ARCHIVED]
        objects += ['KOReaderSyncClient.cpp.o', 'StatsUploadPayload.cpp.o']
        present = [name for name in objects if name in mapping]
        if present:
            raise RuntimeError('retired objects in map: ' + ', '.join(present))
    print('BookSync F05: no retired native writer symbols or map objects')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('elf', type=Path)
    p.add_argument('--nm', default='nm')
    p.add_argument('--map', type=Path)
    p.add_argument('--environment', choices=('default', 'x4-classic', 'x4-pro'))
    args = p.parse_args()
    check(args.elf, args.nm, args.map, args.environment)
