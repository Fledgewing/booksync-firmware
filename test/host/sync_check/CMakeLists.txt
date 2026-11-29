add_executable(BookSyncCheckTest CheckTest.cpp
  ${REPO_ROOT}/src/booksync/storage/SyncCheck.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncCheckTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncCheckTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookSyncCheckTest)
