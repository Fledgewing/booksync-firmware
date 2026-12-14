add_executable(HomeUnwindTest HomeUnwindTest.cpp)
target_include_directories(HomeUnwindTest PRIVATE ${REPO_ROOT}/src/activities)
target_link_libraries(HomeUnwindTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(HomeUnwindTest)
