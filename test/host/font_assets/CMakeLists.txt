add_executable(BookSyncFontAssetsTest FontAssetsTest.cpp ${REPO_ROOT}/src/booksync/services/FontAssets.cpp)
target_include_directories(BookSyncFontAssetsTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncFontAssetsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncFontAssetsTest)
