add_executable(BookSyncNextStopTest NextStopTest.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/NextStop.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/NextStop.cpp
  ${REPO_ROOT}/src/booksync/ui/EditorAddRemove.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp)
target_include_directories(BookSyncNextStopTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncNextStopTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncNextStopTest)
