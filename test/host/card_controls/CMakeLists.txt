add_executable(BookSyncCardControlsTest CardControlsTest.cpp ${REPO_ROOT}/src/booksync/services/CardControls.cpp)
target_include_directories(BookSyncCardControlsTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncCardControlsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncCardControlsTest)
