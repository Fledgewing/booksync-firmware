add_executable(BookSyncSettingsSecurityTest SettingsSecurityTest.cpp
  ${REPO_ROOT}/src/booksync/services/SettingsSecurity.cpp)
target_include_directories(BookSyncSettingsSecurityTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncSettingsSecurityTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncSettingsSecurityTest)

find_package(OpenSSL REQUIRED)
add_executable(BookSyncSettingsCodeFileTest SettingsCodeFileTest.cpp
  ${REPO_ROOT}/src/booksync/services/SettingsSecurity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncSettingsCodeFileTest PRIVATE stubs ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncSettingsCodeFileTest PRIVATE crosspoint_test_common GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(BookSyncSettingsCodeFileTest)

add_test(NAME SettingsRecoveryCapability COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/test_recovery_capability.py)
