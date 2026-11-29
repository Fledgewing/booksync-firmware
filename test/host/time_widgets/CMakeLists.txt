add_executable(BookSyncTimeWidgetsTest TimeWidgetsTest.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Moon.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp

  ${REPO_ROOT}/src/booksync/ui/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/YearAgo.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Achievements.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Dust.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Buddy.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Highlight.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Sync.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/QuickControls.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/NextStop.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Clock.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Moon.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Library.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Lists.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Discover.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Recommended.cpp)
target_include_directories(BookSyncTimeWidgetsTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/test/host/file_publish/stubs)
target_link_libraries(BookSyncTimeWidgetsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncTimeWidgetsTest)
