add_executable(BookSyncHomeViewportTest HomeViewportTest.cpp WidgetCopyTest.cpp WidgetFocusTest.cpp WidgetChromeTest.cpp WidgetChromeLayoutsTest.cpp WidgetDetailsTest.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Buddy.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Achievements.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Dust.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/YearAgo.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Highlight.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Sync.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Clock.cpp)
target_include_directories(BookSyncHomeViewportTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/lib/I18n)
target_link_libraries(BookSyncHomeViewportTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncHomeViewportTest)
