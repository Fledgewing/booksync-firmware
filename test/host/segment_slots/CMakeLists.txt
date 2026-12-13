add_executable(SegmentSlotsTest SegmentSlotsTest.cpp
  ${REPO_ROOT}/src/booksync/storage/PageJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/BatteryJournal.cpp
  ${REPO_ROOT}/src/booksync/services/Battery.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(SegmentSlotsTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(SegmentSlotsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(SegmentSlotsTest)
