"""F31: shared identity input and exact immutable artifact names; no publishing."""
from pathlib import Path
import importlib.util
import json
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('identity', ROOT / 'tools/version/identity.py')
identity = importlib.util.module_from_spec(spec)
spec.loader.exec_module(identity)


class PackagingTests(unittest.TestCase):
    def test_shared_stamps_and_three_asset_stems(self):
        with tempfile.TemporaryDirectory() as directory:
            manifest = Path(directory) / 'version.json'
            for product in ('0.12.0-preview.1', '0.12.0-rc.1', '0.12.0'):
                manifest.write_text(json.dumps({'version': product}))
                tag = f'xteink-v{product}+crossink.2.0.0'
                self.assertEqual(identity.identity(manifest, tag), (product, tag))
                for env, stem in identity.STEMS.items():
                    self.assertEqual(identity.artifact_name(env, tag), f'{stem}-v{product}-crossink.2.0.0.bin')
                self.assertEqual(identity.identity(manifest, test_run=801), ('0.12.0-0.test.801', ''))

    def test_legacy_bridge_keeps_tag_and_existing_asset_names(self):
        with tempfile.TemporaryDirectory() as directory:
            manifest = Path(directory) / 'version.json'
            manifest.write_text('{"version":"0.11.4"}')
            tag = 'xteink-v2.0.0.801+bookorbit.1'
            self.assertEqual(identity.identity(manifest, tag), ('0.11.4', tag))
            for env, stem in identity.STEMS.items():
                self.assertEqual(identity.artifact_name(env, tag), f'{stem}-v2.0.0.801-bookorbit.1.bin')
            manifest.write_text('{"version":"0.12.0"}')
            with self.assertRaises(ValueError):
                identity.identity(manifest, tag)

    def test_test_and_mismatched_inputs_rejected(self):
        self.assertEqual(identity.identity(), ('0.0.0-0.test.1', ''))
        with tempfile.TemporaryDirectory() as directory:
            manifest = Path(directory) / 'version.json'
            for product, tag in [('0.12.0-0.test.1', 'xteink-v0.12.0-0.test.1+crossink.2.0.0'),
                                 ('0.12.0', 'xteink-v0.13.0+crossink.2.0.0'),
                                 ('0.11.4', 'xteink-v0.11.4+crossink.2.0.0'),
                                 ('0.12.0+local', 'xteink-v0.12.0+local+crossink.2.0.0'),
                                 ('0.12.0', 'xteink-v0.12.0+crossink.3.0.0'),
                                 ('0.12.0-rc.0', 'xteink-v0.12.0-rc.0+crossink.2.0.0'),
                                 ('0.12.0-preview.01', ''), ('4294967296.0.0', '')]:
                manifest.write_text(json.dumps({'version': product}))
                with self.assertRaises(ValueError):
                    identity.identity(manifest, tag)
            with self.assertRaises(ValueError):
                identity.identity(tag='xteink-v0.12.0+crossink.2.0.0')
            for run in ('0', '01', '-1', '4294967296', 'bad'):
                with self.assertRaises(ValueError):
                    identity.identity(test_run=run)

    def test_pio_stamps_only_version_translation_unit(self):
        import os
        from unittest.mock import patch
        class Env(dict):
            def BoardConfig(self): return {'build.mcu': self['mcu']}
            def AddBuildMiddleware(self, fn, pattern):
                self.setdefault('middleware', []).append((fn, pattern))
            def AddPostAction(self, pattern, fn): self.package = (pattern, fn)
            def Clone(self): return self
            def Append(self, **kwargs):
                if 'CPPDEFINES' in kwargs: self.defines = kwargs['CPPDEFINES']
                if 'LINKFLAGS' in kwargs: self.setdefault('linkflags', []).extend(kwargs['LINKFLAGS'])
                if 'CCFLAGS' in kwargs: self.setdefault('ccflags', []).extend(kwargs['CCFLAGS'])
            def Object(self, node): return node
            def SConscript(self, path, exports):
                scope = dict(exports, Import=lambda *names: None)
                exec(compile(Path(path).read_text(), str(path), 'exec'), scope)
        for mcu, profile in [('esp32c3', 'default'), ('esp32s3', 'x4-pro')]:
            with self.subTest(mcu=mcu):
                env = Env(PROJECT_DIR=str(ROOT), PIOENV=profile, mcu=mcu)
                with patch.dict(os.environ, {}, clear=True):
                    for script in ('booksync_version.py', 'booksync_adapter_link.py'):
                        exec(compile((ROOT/'scripts'/script).read_text(), script, 'exec'),
                             {'env': env, 'Import': lambda _: None})
                self.assertEqual([pattern for _, pattern in env['middleware']],
                                 ['*src/booksync/system/Version.cpp'])
                self.assertIn('-Wl,--undefined=booksync_update_pick_link', env['linkflags'])
                self.assertIn('-Wl,--undefined=_ZN8booksync7version12sourceCommitEv', env['linkflags'])
                self.assertIn('-flto', env['linkflags'])
                self.assertIn('-fstack-usage', env['linkflags'])
                self.assertIn('-save-temps=obj', env['linkflags'])
                save = ['-msave-restore'] if mcu == 'esp32c3' else []
                self.assertEqual('-msave-restore' in env['linkflags'], bool(save))
                flags = env['ccflags'][0]
                for source in ('src/activities/reader/EpubReaderActivity.cpp',
                               'lib/Epub/Epub.cpp', 'lib/GfxRenderer/GfxRenderer.cpp',
                               'lib/EpdFont/EpdFont.cpp', 'lib/Txt/Txt.cpp', 'lib/Xtc/Xtc.cpp'):
                    self.assertEqual(flags([], [source], env, True), save)
                self.assertEqual(flags([], ['src/activities/settings/SettingsActivity.cpp'], env, True),
                                 ['-flto'] + save if mcu == 'esp32c3' else [])
                for source in ('src/main.cpp', 'lib/hal/HalGPIO.cpp',
                               'freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp'):
                    self.assertEqual(flags([], [source], env, True), [])
                for source in ('src/booksync/server/bookorbit/AnnotationNativeSD.cpp',
                               '/checkout/src/booksync/server/bookorbit/Http.cpp',
                               'src/booksync/storage/FilePublish.cpp', 'src/booksync/storage/LifecycleJournal.cpp',
                               'src/NativeClippingFile.cpp', 'src/booksync/reader/IdentityArchive.cpp',
                               'lib/KOReaderSync/ChapterTextAnchor.cpp'):
                    self.assertEqual(flags([], [source], env, True), ['-flto'] + save)
                for source in ('src/booksync/services/Library.cpp', 'src/booksync/ui/WidgetHost.cpp'):
                    self.assertEqual(flags([], [source], env, True), ['-flto'] + save if save else [])
                for source in ('src/booksync/storage/RemindersStore.cpp',
                               'src/booksync/server/bookorbit/Cover.cpp'):
                    self.assertEqual(flags([], [source], env, True), save)
                for source in ('freeink-sdk/libs/network/NetworkClient.cpp',
                               'src/booksync/interface/Library.h'):
                    self.assertEqual(flags([], [source], env, True), [])
                self.assertEqual(env.defines, ['FREEINK_NET_HOSTNAME_EVIDENCE', 'FREEINK_NET_RESOURCE_EVIDENCE'])
                env['middleware'][0][0](env, 'Version.cpp')
                values = dict(env.defines)
                self.assertIn('0.0.0-0.test.1', values['BOOKSYNC_VERSION'])
                self.assertIn(identity.BASE, values['BOOKSYNC_CROSSINK_BASE'])
                self.assertIn(identity.BASE_COMMIT, values['BOOKSYNC_CROSSINK_COMMIT'])
                self.assertEqual(len(values['BOOKSYNC_SOURCE_COMMIT'].strip('\\"')), 40)


if __name__ == '__main__':
    unittest.main()
