add_executable(ReadOnlySweepTest ReadOnlySweepTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/ReadOnlyCache.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleProgress.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleState.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleMatch.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp
  ${REPO_ROOT}/src/booksync/services/Finish.cpp
  ${REPO_ROOT}/src/booksync/services/SyncOwner.cpp)
target_include_directories(ReadOnlySweepTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_link_libraries(ReadOnlySweepTest PRIVATE BookSyncProgressSupport GTest::gtest_main)
gtest_discover_tests(ReadOnlySweepTest)
