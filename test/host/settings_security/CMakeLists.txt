add_executable(BookSyncSettingsSecurityTest SettingsSecurityTest.cpp
  ${REPO_ROOT}/src/booksync/services/SettingsSecurity.cpp)
target_include_directories(BookSyncSettingsSecurityTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncSettingsSecurityTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncSettingsSecurityTest)
