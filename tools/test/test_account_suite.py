"""Exercise account-runner dispatch against real CTest and GTest programs."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('account_runner', Path(__file__).with_name('test-account-suite.py'))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class DispatchTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='account-dispatch-')
        cls.root = Path(cls.temp.name)
        cls.build = cls.root / 'build'
        cls.out = cls.root / 'results'
        cls.out.mkdir()
        host = Path(os.environ.get('BOOKSYNC_HOST_BUILD', runner.ROOT / 'build/account-host'))
        gtest = host / '_deps/googletest-src'
        if not (gtest / 'CMakeLists.txt').is_file():
            raise RuntimeError('Run via test-account-suite.py, or set BOOKSYNC_HOST_BUILD to a configured host build')
        (cls.root / 'main.cpp').write_text('''
#include <cstdlib>
#include <fstream>
#include <string>
int main(int argc, char** argv) {
  if (std::getenv("RUNNER_FAIL")) return 7;
  if (!std::ifstream("marker") || !std::getenv("CTEST_REGISTERED_ENV")) return 8;
  if (argc == 1) return 0;
  return argc == 3 && std::string(argv[1]) == "fixture argument" && std::ifstream(argv[2]) ? 0 : 9;
}
''')
        (cls.root / 'skip.cpp').write_text('''
#include <gtest/gtest.h>
TEST(AdobeFontObfuscation, AlwaysRuns) { EXPECT_EQ(2 + 2, 4); }
TEST(AdobeFontObfuscation, SuppliedBookFontsPassPreflightAndRasterize) {
  GTEST_SKIP() << "baseline optional fixture unavailable";
}
''')
        (cls.root / 'marker').write_text('fixture')
        (cls.root / 'CMakeLists.txt').write_text('''
cmake_minimum_required(VERSION 3.16)
project(AccountDispatchRegression CXX)
set(CMAKE_CXX_STANDARD 17)
enable_testing()
include(GoogleTest)
add_subdirectory("${GTEST_SOURCE}" googletest EXCLUDE_FROM_ALL)
add_executable(standalone main.cpp)
add_executable(arguments main.cpp)
add_test(NAME plain COMMAND standalone)
add_test(NAME with_arguments COMMAND arguments "fixture argument" "${CMAKE_CURRENT_SOURCE_DIR}/marker")
set_tests_properties(plain with_arguments PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" ENVIRONMENT "CTEST_REGISTERED_ENV=1")
add_executable(AdobeFontObfuscationTest skip.cpp)
target_link_libraries(AdobeFontObfuscationTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AdobeFontObfuscationTest)
add_executable(booksync_account_test skip.cpp)
target_link_libraries(booksync_account_test PRIVATE GTest::gtest_main)
gtest_discover_tests(booksync_account_test TEST_PREFIX "owned:")
''')
        subprocess.run(['cmake', '-S', str(cls.root), '-B', str(cls.build),
                        '-DGTEST_SOURCE=' + str(gtest)], check=True, capture_output=True)
        subprocess.run(['cmake', '--build', str(cls.build), '--parallel', '4'], check=True, capture_output=True)
        cls.tests = json.loads(subprocess.check_output(
            ['ctest', '--test-dir', str(cls.build), '--show-only=json-v1'], text=True))['tests']

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def dispatch(self, target, **extra_env):
        entries = runner.registered_tests(self.build / target, self.tests)
        self.assertTrue(entries)
        return runner.run_ctest(target, entries, self.build, self.out,
                                dict(os.environ, **extra_env))

    def test_standalone_without_gtest_json(self):
        result = self.dispatch('standalone')
        self.assertTrue(result['passed'], result)
        self.assertEqual(result['tests'], 1)
        self.assertFalse((self.out / 'standalone.json').exists())

    def test_arguments_cwd_and_environment_are_preserved(self):
        result = self.dispatch('arguments')
        self.assertTrue(result['passed'], result)
        self.assertIn('fixture argument', result['registrations'][0]['command'])

    def test_real_gtest_baseline_skip_is_reported(self):
        result = self.dispatch('AdobeFontObfuscationTest')
        self.assertTrue(result['passed'], result)
        self.assertEqual(result['tests'], 2)
        self.assertEqual(len(result['baseline_skips']), 1)
        self.assertEqual(result['unexpected_skips'], [])

    def test_same_skip_in_owned_account_target_fails(self):
        result = self.dispatch('booksync_account_test')
        self.assertFalse(result['passed'])
        self.assertEqual(len(result['unexpected_skips']), 1)
        self.assertEqual(result['baseline_skips'], [])

    def test_failed_standalone_assertion_is_not_hidden(self):
        result = self.dispatch('standalone', RUNNER_FAIL='1')
        self.assertFalse(result['passed'])
        self.assertEqual(result['failures'], 1)


if __name__ == '__main__':
    unittest.main()
