find_package(OpenSSL REQUIRED)
add_executable(AcquisitionTest AcquisitionTest.cpp
  ${REPO_ROOT}/src/booksync/services/Acquisition.cpp)
target_include_directories(AcquisitionTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(AcquisitionTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AcquisitionTest)

get_target_property(evidence_sources NativeEvidenceTest SOURCES)
list(FILTER evidence_sources INCLUDE REGEX "/src/booksync/")
add_executable(LiveAcquisitionTest LiveAcquisitionTest.cpp ${evidence_sources}
  ${REPO_ROOT}/src/booksync/server/bookorbit/BookAuthority.cpp
  ${REPO_ROOT}/src/booksync/services/BookFileAccess.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LiveCopies.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LiveAdapter.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Download.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/SyncScopes.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Auth.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Catalog.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementCache.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementSummary.cpp
  ${REPO_ROOT}/src/booksync/services/CopyJobs.cpp
  ${REPO_ROOT}/src/booksync/services/DownloadJobs.cpp
  ${REPO_ROOT}/src/booksync/services/Delivery.cpp
  ${REPO_ROOT}/src/booksync/storage/ProjectionStore.cpp
  ${REPO_ROOT}/src/booksync/storage/Index.cpp
  ${REPO_ROOT}/src/booksync/system/Admission.cpp
  ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_include_directories(LiveAcquisitionTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(LiveAcquisitionTest PRIVATE ../file_publish/stubs
  ${REPO_ROOT}/src ${REPO_ROOT}/lib/KOReaderSync ${REPO_ROOT}/tailnet/shim)
target_link_libraries(LiveAcquisitionTest PRIVATE GTest::gtest_main ArduinoJson OpenSSL::Crypto)
gtest_discover_tests(LiveAcquisitionTest)

set_source_files_properties(${REPO_ROOT}/src/booksync/server/bookorbit/Auth.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# Account sessions are outside this producer fixture, matching the retained adapter suite.
target_sources(LiveAcquisitionTest PRIVATE ${REPO_ROOT}/test/host/live_adapter/OfflineAccount.cpp)
