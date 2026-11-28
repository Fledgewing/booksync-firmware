add_executable(BookSyncWordTest WordTest.cpp WorkerTest.cpp HostTest.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/services/WordWorker.cpp
  ${REPO_ROOT}/src/booksync/services/LookupPool.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp)
target_include_directories(BookSyncWordTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_link_libraries(BookSyncWordTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncWordTest)
