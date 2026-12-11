add_executable(BookSyncRuntimeTest RuntimeTest.cpp
  ${REPO_ROOT}/src/booksync/system/SyncRuntime.cpp)
target_include_directories(BookSyncRuntimeTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookSyncRuntimeTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookSyncRuntimeTest)
add_executable(BookSyncIssueMapTest IssueMapTest.cpp)
target_include_directories(BookSyncIssueMapTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookSyncIssueMapTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookSyncIssueMapTest)
