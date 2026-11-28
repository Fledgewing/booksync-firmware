add_executable(BookSyncHighlightWidgetTest HighlightWidgetTest.cpp
 ${REPO_ROOT}/src/booksync/services/widgets/Highlight.cpp
 ${REPO_ROOT}/src/booksync/services/Layout.cpp
 ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
 ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
 ${REPO_ROOT}/src/booksync/ui/widgets/Highlight.cpp
 ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
 ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
 ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
 ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp)
target_include_directories(BookSyncHighlightWidgetTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncHighlightWidgetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncHighlightWidgetTest)
