add_executable(BookStatusTest BookStatusTest.cpp
  ${REPO_ROOT}/src/booksync/services/BookStatus.cpp
  ${REPO_ROOT}/src/booksync/services/Finish.cpp
  ${REPO_ROOT}/src/booksync/services/SyncOwner.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookStatusTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookStatusTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookStatusTest)

find_package(OpenSSL REQUIRED)
get_target_property(status_acquisition_sources LiveAcquisitionTest SOURCES)
get_target_property(status_phase_sources BookSyncPhaseHttpTest SOURCES)
list(FILTER status_acquisition_sources INCLUDE REGEX "/src/|/tailnet/")
list(FILTER status_phase_sources INCLUDE REGEX "/src/")
set(status_live_sources ${status_acquisition_sources} ${status_phase_sources}
  ${REPO_ROOT}/src/booksync/server/bookorbit/LiveBookStatus.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/NativeStateStore.cpp
  ${REPO_ROOT}/src/booksync/services/BookStatus.cpp
  ${REPO_ROOT}/src/activities/reader/BookReadingStats.cpp
  ${REPO_ROOT}/src/activities/reader/StatsCounterId.cpp)
list(REMOVE_DUPLICATES status_live_sources)
add_executable(LiveBookStatusTest LiveBookStatusTest.cpp
  ${REPO_ROOT}/test/book_reading_stats_atomic/ReadingStatsLinkStubs.cpp ${status_live_sources})
target_include_directories(LiveBookStatusTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${REPO_ROOT}/test/host/file_publish/stubs)
target_include_directories(LiveBookStatusTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/src/activities/reader
  ${REPO_ROOT}/lib/KOReaderSync ${REPO_ROOT}/tailnet/shim)
target_link_libraries(LiveBookStatusTest PRIVATE GTest::gtest_main ArduinoJson OpenSSL::Crypto)
set_source_files_properties(${REPO_ROOT}/src/activities/reader/StatsCounterId.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
set_source_files_properties(${REPO_ROOT}/src/booksync/server/bookorbit/Auth.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
gtest_discover_tests(LiveBookStatusTest)

# Account sessions are outside this producer fixture, matching the retained adapter suite.
target_sources(LiveBookStatusTest PRIVATE ${REPO_ROOT}/test/host/live_adapter/OfflineAccount.cpp)
