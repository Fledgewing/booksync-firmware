foreach(profile IN ITEMS Full C3)
  add_executable(BookSyncWidgetProfile${profile}Test ProfileTest.cpp
    ${REPO_ROOT}/src/booksync/ui/EditorAddRemove.cpp
    ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp)
  target_include_directories(BookSyncWidgetProfile${profile}Test PRIVATE ${REPO_ROOT}/src)
  target_compile_definitions(BookSyncWidgetProfile${profile}Test PRIVATE BOOKSYNC_WIDGET_C3=$<STREQUAL:${profile},C3>)
  target_link_libraries(BookSyncWidgetProfile${profile}Test PRIVATE crosspoint_test_common GTest::gtest_main)
  gtest_discover_tests(BookSyncWidgetProfile${profile}Test TEST_PREFIX "${profile}.")
endforeach()
add_executable(BookSyncWidgetTextHostTest TextHostTest.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp)
target_include_directories(BookSyncWidgetTextHostTest PRIVATE ${REPO_ROOT}/src)
target_compile_definitions(BookSyncWidgetTextHostTest PRIVATE BOOKSYNC_WIDGET_C3=1)
target_compile_options(BookSyncWidgetTextHostTest PRIVATE -O2)
target_link_libraries(BookSyncWidgetTextHostTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncWidgetTextHostTest)
