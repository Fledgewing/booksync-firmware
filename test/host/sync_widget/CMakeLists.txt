add_executable(BookSyncSyncWidgetTest SyncWidgetTest.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Sync.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Sync.cpp)
target_include_directories(BookSyncSyncWidgetTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncSyncWidgetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncSyncWidgetTest)
