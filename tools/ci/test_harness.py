#!/usr/bin/env python3
"""Fail-closed harness fixtures complement the unchanged shared parser tests."""
from pathlib import Path
import ast
import struct
import subprocess
import sys
import tempfile
import unittest
from measure import validate_partitions, validate_partition_binary, saved_change_journal_stack

CONFIG = {'app_slot_bytes': 6553600}

class HarnessTests(unittest.TestCase):
    def test_linux_panel_patch_uses_fetched_source_not_missing_variant(self):
        root = Path(__file__).resolve().parents[2]
        callbacks = {}
        class Env:
            def subst(self, value): return 'unused'
            def AddBuildMiddleware(self, callback, pattern): callbacks[pattern] = callback
            def Append(self, **values): pass
            def Object(self, node): return node
        class Node:
            def __init__(self, path, source=None): self.path, self.source = path, source
            def get_abspath(self): return str(self.path)
            def srcnode(self): return self.source or self
        script = (root / 'tools/ci/simulator_build.py').read_text().replace(
            'if sys.platform != "linux":', 'if False:')
        env = Env()
        exec(compile(script, 'simulator_build.py', 'exec'), {'env': env, 'Import': lambda *a: None})
        patch = callbacks['*/simulator/src/HalDisplay.cpp']
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'HalDisplay.cpp'
            source.write_text('  sdl_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);')
            variant = Node(Path(directory) / 'missing-build-variant.cpp', Node(source))
            self.assertIs(patch(env, variant), variant)
            once = source.read_text()
            self.assertIn('SDL_RENDERER_SOFTWARE', once)
            patch(env, variant)
            self.assertEqual(source.read_text(), once)
            source.write_text('changed pin')
            with self.assertRaises(RuntimeError): patch(env, variant)

    def test_reading_stack_middleware_has_one_builder_per_source(self):
        import fnmatch
        root = Path(__file__).resolve().parents[2]
        class Collector:
            def __init__(self):
                self.patterns = []
                self.callbacks = []
            def AddBuildMiddleware(self, callback, pattern):
                self.patterns.append(pattern)
                self.callbacks.append((callback.__name__,pattern))
        collector = Collector()
        exec(compile((root / 'tools/ci/reading_stack.py').read_text(), 'reading_stack.py', 'exec'),
             {'env': collector, 'Import': lambda name: None})
        for directory in ('src', 'lib'):
            for source in (root / directory).rglob('*.cpp'):
                matches = [pattern for pattern in collector.patterns if fnmatch.fnmatch(str(source), pattern)]
                self.assertLessEqual(len(matches), 1, f'{source.relative_to(root)}: {matches}')

    def test_c3_lto_preserves_each_strict_application_frame_gate(self):
        import fnmatch
        root = Path(__file__).resolve().parents[2]
        records=[]
        class Frames:
            def AddBuildMiddleware(self,callback,pattern):
                records.append((callback.__name__,pattern))
        exec(compile((root/'tools/ci/reading_stack.py').read_text(),'reading_stack.py','exec'),
             {'env':Frames(),'Import':lambda *names:None})
        class Build:
            def __init__(self): self.flags=[]
            def BoardConfig(self): return {'build.mcu':'esp32c3'}
            def Append(self,**values): self.flags.extend(values.get('CCFLAGS',[]))
        build=Build()
        exec(compile((root/'src/booksync/server/bookorbit/SyncBuild.py').read_text(),'SyncBuild.py','exec'),
             {'env':build,'phase':'compile','Import':lambda *names:None})
        generator=next(flag for flag in build.flags if callable(flag))
        for source in (root/'src/booksync').rglob('*.cpp'):
            if '/server/' in str(source): continue  # private/native cohort has its separate final-link gate
            strict=any(name in ('bounded_reading_frame','bounded_reminder_frame') and
                       fnmatch.fnmatch(str(source),pattern) for name,pattern in records)
            strict = strict or source.name in ('SavedChangesScan.cpp', 'SavedChangesRuntime.cpp')
            if strict:
                self.assertNotIn('-flto',generator(None,[str(source)],build,True),str(source.relative_to(root)))

    def test_saved_change_journal_final_frame_is_required_and_bounded(self):
        c3 = 'src/booksync/storage/LifecycleJournal.cpp:191:15:usage\t160\tstatic'
        qualified = 'src/booksync/storage/LifecycleJournal.cpp:191:15:booksync::storage::LifecycleJournal::usage()\t160\tstatic'
        self.assertIn(c3, saved_change_journal_stack(c3))
        self.assertIn(qualified, saved_change_journal_stack(qualified))
        for text in ('', c3.replace('usage', 'recover'), c3.replace('160', '513'), c3.replace('static', 'dynamic')):
            with self.assertRaises(RuntimeError):
                saved_change_journal_stack(text)

    def test_simulator_scenarios_are_reachable(self):
        script = Path(__file__).resolve().parents[2] / 'test/simulator/boot.py'
        terminated = False
        scenarios = set()
        for statement in ast.parse(script.read_text()).body:
            calls = [node for node in ast.walk(statement) if isinstance(node, ast.Call)
                     and isinstance(node.func, ast.Attribute) and node.func.attr == 'run'
                     and isinstance(node.func.value, ast.Name) and node.func.value.id == 'subprocess']
            self.assertFalse(terminated and calls, 'Simulator scenario is after an unconditional exit')
            for call in calls:
                scenarios.update(node.value for node in ast.walk(call)
                                 if isinstance(node, ast.Constant) and isinstance(node.value, str))
            terminated = terminated or isinstance(statement, ast.Raise)
        self.assertIn('test/simulator/widgets.py', scenarios)
        self.assertIn('test/simulator/catalog_jobs.py', scenarios)
        self.assertIn('test/simulator/lifecycle_stats.py', scenarios)
        self.assertIn('test/simulator/activation.py', scenarios)

    def test_native_annotation_image_retains_concrete_paths_without_obsolete_projection(self):
        from retired_writers import NATIVE_ANNOTATION_REQUIRED, annotation_projection_symbols
        complete = '\n'.join(NATIVE_ANNOTATION_REQUIRED)
        self.assertEqual(annotation_projection_symbols(complete), [])
        for required in NATIVE_ANNOTATION_REQUIRED:
            self.assertTrue(annotation_projection_symbols('\n'.join(
                symbol for symbol in NATIVE_ANNOTATION_REQUIRED if symbol != required)))
        for obsolete in ('booksync_annotation_application_link', 'booksync_annotation_workspace_link',
                         'booksync_native_annotation_storage_link', 'ClippingStore::applyProjection('):
            self.assertTrue(annotation_projection_symbols(complete + '\n' + obsolete))

    def test_final_lto_native_frames_are_bounded_and_required(self):
        from retired_writers import annotation_stack_usage
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with self.assertRaisesRegex(RuntimeError, 'missing'):
                annotation_stack_usage(root)
            path = root / 'firmware.elf.ltrans0.ltrans.su'
            rows = ('src/booksync/server/bookorbit/AnnotationNativeSD.cpp:1:1:snapshot\t512\tstatic\n'
                    'src/booksync/server/bookorbit/AnnotationWorkspaceSD.cpp:1:1:apply\t256\tstatic\n'
                    'freeink-sdk/libs/network/SecureHttpClient.h:1:1:readFixed\t2112\tstatic\n'
                    '<built-in>:_sub_I_65535_0\t16\tstatic\n')
            path.write_text(rows)
            self.assertIn('snapshot', annotation_stack_usage(root))
            for bad in (rows.replace('512\tstatic', '513\tstatic'),
                        rows.replace('512\tstatic', '512\tdynamic'),
                        rows.replace('AnnotationNativeSD.cpp', 'Other.cpp')):
                path.write_text(bad)
                with self.assertRaises(RuntimeError):
                    annotation_stack_usage(root)

    def test_xtensa_clone_names_remain_visible_to_image_guards(self):
        from retired_writers import demangle_symbols, RETIRED
        base = '_ZN18NativeClippingFile5applyERKNS_5PatchE21NativeProjectionHooks'
        actual = demangle_symbols('10 257 T ' + base + '$constprop$0\n', 'c++filt')
        self.assertIn('NativeClippingFile::apply(', actual)
        self.assertIn('.constprop.0', actual)
        hidden = '_ZN17ReadingSyncUpload5statsEv$isra$1'
        self.assertIsNotNone(RETIRED.search(demangle_symbols(hidden, 'c++filt')))
        unknown = base + '$unknown$0'
        self.assertIn('$unknown$0', demangle_symbols(unknown, 'c++filt'))

    def test_partitions(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory) / 'partitions.csv'
            for sizes, passes in [(['0x640000', '0x640000'], True),
                                  (['0x640000'], False), (['0x640000', '0x630000'], False), ([], False)]:
                p.write_text('\n'.join(f'app{i},app,ota_{i},0x10000,{size},' for i,size in enumerate(sizes)))
                if passes:
                    validate_partitions(p, CONFIG)
                else:
                    with self.assertRaises(ValueError):
                        validate_partitions(p, CONFIG)

    def test_binary_partitions(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory) / 'partitions.bin'
            def entry(subtype, address, size):
                return struct.pack('<HBBII16sI', 0x50aa, 0, subtype, address, size, b'app', 0)
            good = entry(0x10, 0x10000, 6553600) + entry(0x11, 0x650000, 6553600)
            p.write_bytes(good)
            validate_partition_binary(p, CONFIG)
            for bad in (b'', good[:32], good[:32] + entry(0x11, 0x650000, 6553599),
                        entry(0x10, 0x20000, 6553600) + good[32:]):
                p.write_bytes(bad)
                with self.assertRaises(ValueError):
                    validate_partition_binary(p, CONFIG)

    def test_missing_image(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory)
            (p / 'build.log').write_text('RAM: (used 10 bytes from 100 bytes)')
            result = subprocess.run([sys.executable, str(Path(__file__).with_name('size_report.py')),
                                     '--environment', 'default', '--bin', str(p / 'absent.bin'),
                                     '--log', str(p / 'build.log'), '--out', str(p / 'out')], capture_output=True)
            self.assertEqual(result.returncode, 2)
            self.assertFalse((p / 'out').exists())

if __name__ == '__main__':
    unittest.main()
