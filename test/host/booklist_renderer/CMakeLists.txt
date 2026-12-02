add_executable(BookSyncBookListRendererTest BookListRendererTest.cpp ArtworkCacheTest.cpp CoverRasterTest.cpp BookListHostTest.cpp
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
  ${REPO_ROOT}/src/booksync/ui/widgets/Library.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Lists.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Discover.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Recommended.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp)
target_include_directories(BookSyncBookListRendererTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_link_libraries(BookSyncBookListRendererTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncBookListRendererTest)
