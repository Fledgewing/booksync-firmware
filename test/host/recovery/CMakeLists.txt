add_executable(BookSyncRecoveryTest RecoveryTest.cpp ${REPO_ROOT}/src/booksync/services/Recovery.cpp ${REPO_ROOT}/src/booksync/services/StorageStatus.cpp ${REPO_ROOT}/src/booksync/storage/RecoveryStore.cpp ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncRecoveryTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncRecoveryTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncRecoveryTest)
