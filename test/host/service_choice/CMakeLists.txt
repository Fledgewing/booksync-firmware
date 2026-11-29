add_executable(BookSyncServiceChoiceTest ChoiceTest.cpp
  ${REPO_ROOT}/src/booksync/storage/ServiceChoice.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncServiceChoiceTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncServiceChoiceTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookSyncServiceChoiceTest)
