add_executable(BookDetailTest BookDetailTest.cpp ${REPO_ROOT}/src/booksync/ui/BookDetail.cpp)
target_include_directories(BookDetailTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookDetailTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookDetailTest)
