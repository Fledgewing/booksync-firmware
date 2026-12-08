add_executable(BookSyncClockValuesTest ClockValuesTest.cpp ${REPO_ROOT}/src/booksync/services/Clock.cpp ${REPO_ROOT}/src/booksync/system/ClockRuntime.cpp)
target_include_directories(BookSyncClockValuesTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncClockValuesTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncClockValuesTest)
add_test(NAME ClockBootSources
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_clock_boot.py ${REPO_ROOT})
