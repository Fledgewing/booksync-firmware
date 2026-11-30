add_executable(BookSyncConnectionsTest ConnectionsTest.cpp
  ${REPO_ROOT}/src/booksync/services/Connections.cpp)
target_include_directories(BookSyncConnectionsTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookSyncConnectionsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncConnectionsTest)
