add_executable(BookSyncScopesTest ScopesTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/SyncScopes.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncScopesTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncScopesTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncScopesTest)
