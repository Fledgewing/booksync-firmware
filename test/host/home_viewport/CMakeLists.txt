add_executable(BookSyncHomeViewportTest HomeViewportTest.cpp WidgetCopyTest.cpp WidgetFocusTest.cpp)
target_include_directories(BookSyncHomeViewportTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/lib/I18n)
target_link_libraries(BookSyncHomeViewportTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncHomeViewportTest)
