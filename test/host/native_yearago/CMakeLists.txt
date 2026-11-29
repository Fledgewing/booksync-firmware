add_executable(BookSyncNativeYearAgoTest NativeYearAgoTest.cpp
  ${REPO_ROOT}/src/booksync/services/NativeYearAgo.cpp
  ${REPO_ROOT}/src/booksync/services/PersonalWorker.cpp
${REPO_ROOT}/src/booksync/services/widgets/Highlight.cpp
  ${REPO_ROOT}/src/booksync/services/NativePersonalSource.cpp
  ${REPO_ROOT}/src/booksync/services/SavedNativePassages.cpp
  ${REPO_ROOT}/src/booksync/services/PersonalReading.cpp
${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
${REPO_ROOT}/src/booksync/services/widgets/PersonalWidgets.cpp
  ${REPO_ROOT}/src/booksync/services/ReadingStats.cpp
  ${REPO_ROOT}/lib/uzlib/src/uzlib_checksums.c
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/storage/PageJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/Index.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/reader/Capture.cpp
  ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
  ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp)
target_include_directories(BookSyncNativeYearAgoTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/lib/uzlib/src)
target_link_libraries(BookSyncNativeYearAgoTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncNativeYearAgoTest)

set_source_files_properties(${REPO_ROOT}/src/booksync/services/PersonalReading.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(BookSyncNativeYearAgoTest PRIVATE OpenSSL::Crypto)
endif()
