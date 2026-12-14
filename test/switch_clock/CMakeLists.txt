add_executable(SwitchClockTest SwitchClockTest.cpp)
target_include_directories(SwitchClockTest PRIVATE ${REPO_ROOT}/src/activities)
target_link_libraries(SwitchClockTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(SwitchClockTest)
