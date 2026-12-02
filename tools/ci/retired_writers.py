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


def demangle_symbols(text, filt):
    # Xtensa emits $constprop$N / $isra$N suffixes that GNU c++filt does not
    # decode. Canonicalize only known compiler clone suffixes, then demangle.
    # Preserve addresses/sizes and leave unknown decorations untouched.
    renamed = re.sub(r'(\b_Z[A-Za-z0-9_]+)((?:\$(?:constprop|isra|part)\$[0-9]+)+)',
                     lambda match: match[1] + match[2].replace('$', '.'), text)
    return subprocess.check_output([str(filt)], input=renamed, text=True)


def annotation_stack_usage(build):
    # LTO moves code generation to the link. Validate those final frames rather
    # than stale or empty per-translation-unit .su files from the bytecode pass.
    paths = sorted(Path(build).glob('firmware.elf.ltrans*.su'))
    if not paths:
        raise RuntimeError('missing final adapter stack evidence')
    bounded = {'SourceFile.cpp', 'NativeCaptureGate.cpp', 'IdentityClaim.cpp', 'IdentityArchive.cpp',
               'NativeBookmarkFile.cpp', 'NativeClippingFile.cpp', 'ChapterTextAnchor.cpp', 'NativeTrust.cpp', 'PhaseJson.cpp', 'PhasePayload.cpp', 'PhaseHttp.cpp', 'LifecycleFinish.cpp',
               'ProgressCapture.cpp', 'NativeProgress.cpp', 'NativeStateStore.cpp',
               'NativeState.cpp', 'AnnotationRecord.cpp', 'AnnotationSpool.cpp',
               'AnnotationApplication.cpp', 'AnnotationWorkspaceSD.cpp', 'AnnotationReplica.cpp',
               'NativeAnnotationLedger.cpp', 'AnnotationIndex.cpp', 'AnnotationNativeSD.cpp',
               'AnnotationLocator.cpp', 'LiveCopies.cpp', 'LiveSync.cpp', 'LiveSyncPhases.cpp', 'NativeDelivery.cpp', 'MatchBindings.cpp', 'SyncScopes.cpp', 'PreparedCapture.cpp', 'NativeArchive.cpp', 'ServiceChoice.cpp', 'SyncCheck.cpp', 'LibrarySync.cpp', 'SyncRuntime.cpp', 'Account.cpp', 'AccountSignIn.cpp', 'LibraryAccount.cpp', 'AccountPassword.cpp', 'AccountHttp.cpp'}
    seen = set()
    text = ''.join(path.read_text() for path in paths)
    for line in text.splitlines():
        fields = line.split('\t')
        match = re.match(r'(.+?):[0-9]+:[0-9]+:', fields[0])
        if not match:
            if (len(fields) == 3 and fields[0].startswith('<built-in>:')
                    and fields[1].isdigit() and fields[2] == 'static'):
                continue
            raise RuntimeError('invalid final adapter stack record')
        source = match[1].replace('\\', '/')
        name = source.rsplit('/', 1)[-1]
        owned = any(part in '/' + source for part in (
            '/src/booksync/', '/src/NativeBookmarkFile.cpp', '/src/NativeClippingFile.cpp',
            '/lib/KOReaderSync/ChapterTextAnchor.cpp'))
        if name not in bounded or not owned:
            continue
        seen.add(name)
        if len(fields) != 3 or not fields[1].isdigit() or int(fields[1]) > 512 or fields[2] != 'static':
            raise RuntimeError('native annotation frame exceeds static 512-byte gate: ' + line)
    if not {'AnnotationNativeSD.cpp', 'AnnotationWorkspaceSD.cpp'} <= seen:
        raise RuntimeError('missing final native provider stack evidence')
    return text


def annotation_projection_symbols(symbols):
    problems = ['missing concrete annotation path: ' + name
                for name in NATIVE_ANNOTATION_REQUIRED if name not in symbols]
    for name in ('booksync_annotation_application_link', 'booksync_annotation_workspace_link',
                 'booksync_native_annotation_storage_link', 'ClippingStore::applyProjection('):
        if name in symbols:
            problems.append('obsolete annotation projection linked: ' + name)
    return problems


def check(elf, nm='nm', map_path=None, environment=None):
    filt = str(nm).removesuffix('nm') + 'c++filt'
    symbols = demangle_symbols(subprocess.check_output([str(nm), '-C', str(elf)], text=True), filt)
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
        demangled = demangle_symbols(mapping, filt)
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
