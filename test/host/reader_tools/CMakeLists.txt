add_executable(BookSyncReaderToolsTest ReaderToolsTest.cpp ${REPO_ROOT}/src/booksync/services/ReaderTools.cpp)
target_include_directories(BookSyncReaderToolsTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncReaderToolsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncReaderToolsTest)
