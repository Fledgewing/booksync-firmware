"""Rejection cases use the same production guards as CI."""
import gzip
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/test'))
import boundary


class Boundaries(unittest.TestCase):
    def test_rejection_fixtures(self):
        for fixture in sorted((ROOT / 'test/fixtures/boundary').glob('*.cpp')):
            with self.subTest(fixture=fixture.name):
                self.assertTrue(boundary.server_errors('src/booksync/ui/Probe.cpp', fixture.read_text()) or
                                boundary.ui_source_errors('src/booksync/ui/Probe.cpp', fixture.read_text()))

    def test_comments_are_ignored_strings_are_not(self):
        self.assertFalse(boundary.server_errors('src/booksync/ui/Probe.cpp', '// BookOrbit\n/* BookOrbit */'))
        for source in ('"//BookOrbit"', 'R"tag(BookOrbit)tag"', '"BoOkOrBiT"',
                       '"Book" "Orbit"', '"Book\\x4f" "rbit"', '"Book\\117rbit"',
                       '#if 0\nusing X = BookOrbitClient;\n#endif', '"/api/v1/books"', '"readStatus"'):
            with self.subTest(source=source):
                self.assertTrue(boundary.server_errors('src/booksync/system/Bootstrap.cpp', source))

    def test_only_real_adapter_and_import_are_protocol_roles(self):
        for path in ('src/booksync/server/bookorbit/Client.cpp', 'src/booksync/import/Inventory.cpp'):
            self.assertFalse(boundary.server_errors(path, 'BookOrbitClient client;'))
        self.assertTrue(boundary.server_errors('src/booksync/server/other/Client.cpp', 'BookOrbitClient client;'))

    def test_alias_forward_declaration_and_hidden_call(self):
        for source in ('using Alias = PrivateStore;', 'class PrivateStore;', 'void hiddenWrite(); hiddenWrite();',
                       '#include <HTTPClient.h>', '#include "../storage/Index.h"',
                       '#include "booksync/ui/../storage/Index.h"'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/ui/Probe.cpp', source))

    def test_new_stale_and_transitive_entries(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / 'src/booksync/ui').mkdir(parents=True)
            (root / 'src/booksync/interface').mkdir()
            (root / 'src/booksync/ui/A.h').write_text('#include "../interface/Leak.h"')
            (root / 'src/booksync/interface/Leak.h').write_text('#include <HTTPClient.h>')
            inventory = {
                'src/booksync/ui/A.h': {'role': 'ui', 'rationale': 'test'},
                'src/booksync/interface/Leak.h': {'role': 'interface', 'rationale': 'test'},
                'src/missing.cpp': {'role': 'retained-runtime', 'rationale': 'test'}}
            errors = boundary.ui_errors(root, inventory)
            self.assertTrue(any('HTTPClient' in e for e in errors), errors)
            self.assertTrue(any('stale' in e for e in errors), errors)
            (root / 'src/.hidden').mkdir()
            (root / 'src/.hidden/Probe.cpp').write_text('')
            self.assertIn('src/.hidden/Probe.cpp', boundary.files(root))
            (root / 'src/new.cpp').write_text('')
            self.assertTrue(any('unclassified' in e for e in boundary.ui_errors(root, inventory)))

    def test_generated_resource_is_scanned(self):
        self.assertTrue(boundary.server_errors('src/network/html/probe.generated.h', '"BookOrbit"'))
        self.assertTrue(boundary.server_errors('web/assets/probe.json', '{"label":"BookOrbit"}'))

    def test_disabled_alias_to_private_product_export(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            ui = root / 'src/booksync/ui/Probe.cpp'
            private = root / 'src/booksync/services/Hidden.h'
            ui.parent.mkdir(parents=True)
            private.parent.mkdir(parents=True)
            private.write_text('void hiddenService();')
            ui.write_text('#if 0\nusing Alias = decltype(hiddenService);\n#endif')
            inventory = {str(path.relative_to(root)): {'role': role, 'rationale': 'fixture'}
                         for path, role in ((ui, 'ui'), (private, 'services'))}
            self.assertTrue(any('hiddenService' in e for e in boundary.ui_errors(root, inventory)))

    def test_compressed_generated_resource(self):
        payload = gzip.compress(b'BookOrbit', mtime=0)
        source = 'const unsigned char data[] = {' + ','.join(f'0x{x:02x}' for x in payload) + '};'
        self.assertTrue(boundary.server_errors('src/network/html/Probe.generated.h', source))

    def test_token_pasting_cannot_hide_vendor(self):
        self.assertTrue(boundary.server_errors('src/booksync/services/Probe.cpp', '#define X Book ## Orbit'))

    def test_public_header_cannot_expose_private_handle(self):
        for source in ('class PrivateStore;', 'class Secret;', 'void* handle;', 'Secret& handle;'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Leak.h', source))

    def test_concrete_window_copy_does_not_allow_opaque_handles(self):
        self.assertFalse(boundary.ui_source_errors('src/booksync/interface/Probe.h',
                                                  'void copy(LibraryWindow& out);'))
        for source in ('LibraryWindow* handle;', 'Secret& out;', 'void* out;',
                       'LibraryWindow& out;', 'struct Bad { LibraryWindow& out; };',
                       'struct Bad { LibraryWindow& out, other; };'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))

    def test_query_value_references_do_not_admit_handles(self):
        for source in ('void copy(QueryResult& out);', 'void copy(CompactQueryResult& out);', 'bool request(const QueryRequest&);'):
            self.assertFalse(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))
        for source in ('QueryResult* handle;', 'CompactQueryResult* handle;', 'CompactQueryResult& member;', 'QueryResult& member;',
                       'const QueryRequest& member;', 'bool request(Secret&);',
                       'bool request(const QueryRequest*&);'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))

    def test_concrete_bitmap_copy_does_not_allow_handles(self):
        self.assertFalse(boundary.ui_source_errors('src/booksync/interface/Probe.h',
                                                  'bool readCover(CoverReference ref, CoverBitmap& out);'))
        for source in ('CoverBitmap* out;', 'CoverBitmap& out;', 'CoverBitmap& out();',
                       'struct Bad { CoverBitmap& out; };', 'bool copy(Secret& out);'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))

    def test_reminder_value_references_do_not_admit_handles(self):
        for source in ('void copy(ReminderList& out);', 'bool due(ReminderDue& out);',
                       'bool mutate(const ReminderMutation&);',
                       'bool claim(const ReminderDue&, uint64_t);'):
            self.assertFalse(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))
        for source in ('ReminderList* handle;', 'ReminderDue& member;',
                       'const ReminderMutation& member;', 'bool claim(const ReminderDue*&);'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Probe.h', source))

    def test_build_hook_outside_script_directory_is_inventoried(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / 'platformio.ini').write_text('[env:test]\nextra_scripts =\n  pre:tools/ci/new_hook.py\n')
            self.assertIn('tools/ci/new_hook.py', boundary.files(root))
            self.assertTrue(any('unclassified' in e for e in boundary.ui_errors(root, {})))

    def test_vendor_paths_and_macro_includes(self):
        self.assertTrue(boundary.server_errors('web/assets/BookOrbit.png', ''))
        self.assertTrue(boundary.ui_source_errors('src/booksync/ui/Probe.cpp', '#define H "HTTPClient.h"\n#include H'))

    def test_resource_comment_rules_and_escapes(self):
        for path, source in (('web/assets/probe.yaml', 'url: https://BookOrbit'),
                             ('web/assets/probe.yaml', 'label: "hello # BookOrbit"'),
                             ('web/assets/probe.json', '"\\u0042ookOrbit"')):
            self.assertTrue(boundary.server_errors(path, source))
        self.assertFalse(boundary.server_errors('web/assets/probe.yaml', '# BookOrbit'))
        self.assertFalse(boundary.server_errors('web/assets/probe.html', '<!-- BookOrbit -->'))

    def test_pinned_transport_cannot_hide_modified_or_wrong_revision_inputs(self):
        original = boundary.subprocess.check_output
        module = str(ROOT / 'tailnet/third_party/microlink')
        for kind in ('pin', 'dirty'):
            def altered(command, **kwargs):
                if len(command) > 2 and command[2] == module:
                    if kind == 'pin' and 'rev-parse' in command:
                        return '0' * 40 + '\n'
                    if kind == 'dirty' and 'status' in command:
                        return '?? unclassified.cpp\n'
                return original(command, **kwargs)
            with patch.object(boundary.subprocess, 'check_output', side_effect=altered):
                errors = boundary.check_ui(ROOT)
            self.assertTrue(any('microlink:' in error for error in errors), errors)
    def test_public_interface_cannot_include_ui(self):
        self.assertTrue(boundary.ui_source_errors('src/booksync/interface/Leak.h',
                                                 '#include "booksync/ui/Home.h"'))

    def test_account_form_values_do_not_allow_opaque_handles(self):
        path = 'src/booksync/interface/Probe.h'
        self.assertFalse(boundary.ui_source_errors(path, 'void read(AccountFormView& out);'))
        self.assertFalse(boundary.ui_source_errors(path, 'void submit(AccountEntry& entry);'))
        for declaration in ('void read(AccountFormView* out);', 'void submit(AccountEntry* entry);',
                            'void read(PrivateForm& out);', 'void submit(PrivateEntry& entry);',
                            'struct AccountEntry; void submit(AccountEntry& entry);'):
            self.assertTrue(boundary.ui_source_errors(path, declaration), declaration)

    def test_stats_batch_value_does_not_allow_opaque_handles(self):
        path = 'src/booksync/interface/Probe.h'
        self.assertFalse(boundary.ui_source_errors(path, 'void read(StatsWidgetBatch& out);'))
        for declaration in ('void read(StatsWidgetBatch* out);', 'void read(PrivateStats& out);',
                            'struct StatsWidgetBatch; void read(StatsWidgetBatch& out);'):
            self.assertTrue(boundary.ui_source_errors(path, declaration), declaration)

    def test_import_cannot_link_transport(self):
        for include in ('HTTPClient.h', 'mbedtls/ssl.h', 'wolfssl/ssl.h', 'tailnet/shim/Tailnet.h'):
            self.assertTrue(boundary.ui_source_errors('src/booksync/import/Probe.cpp', '#include <'+include+'>'))
        self.assertFalse(boundary.ui_source_errors('src/booksync/import/Probe.cpp', '#include <mbedtls/sha256.h>'))

    def test_reader_projection_reference_is_only_an_output_value(self):
        path = 'src/booksync/interface/Probe.h'
        self.assertFalse(boundary.ui_source_errors(path, 'void read(ReaderToolsView& out);'))
        for source in ('ReaderToolsView* out;', 'ReaderToolsView& member;',
                       'struct ReaderToolsView; void read(ReaderToolsView& out);',
                       'void read(PrivateReaderTools& out);'):
            self.assertTrue(boundary.ui_source_errors(path, source))

    def test_language_casts_are_not_private_service_identifiers(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            private = root / 'src/booksync/services'
            private.mkdir(parents=True)
            (root / 'src/booksync/interface').mkdir()
            (private / 'Probe.cpp').write_text('int secretPort(); unsigned cast() { return int(2); }')
            names = boundary.private_product_symbols(root)
            self.assertNotIn('int', names)
            self.assertNotIn('unsigned', names)
            self.assertIn('secretPort', names)

    def test_qualified_calls_and_local_initializers_are_not_private_declarations(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);private=root/'src/booksync/services';private.mkdir(parents=True)
            (root/'src/booksync/interface').mkdir()
            (private/'Probe.cpp').write_text("""
              int secretPort(); class PrivateEngine { void privateMethod(int n=0); };
              void run() { return Menu::item(1); }
              void probe() { const std::string_view candidate(alias.data()); }
              Owner::Owner(Value account): first_(0), account_(account) {}
            """)
            names=boundary.private_product_symbols(root)
            for name in ('secretPort','PrivateEngine','privateMethod'):self.assertIn(name,names)
            for name in ('item','candidate','account_','first_'):self.assertNotIn(name,names)


if __name__ == '__main__':
    unittest.main()
