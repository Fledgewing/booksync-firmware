add_executable(BookSyncPhaseJsonTest JsonTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseJson.cpp)
target_include_directories(BookSyncPhaseJsonTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncPhaseJsonTest PRIVATE GTest::gtest_main)
gtest_discover_tests(BookSyncPhaseJsonTest)

add_executable(BookSyncPhasePayloadTest PayloadTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhasePayload.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseJson.cpp)
target_include_directories(BookSyncPhasePayloadTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncPhasePayloadTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncPhasePayloadTest)

add_executable(BookSyncPhaseHttpTest TransportTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseHttp.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleFinish.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhasePayload.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseJson.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleProgress.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleMatch.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp
  ${REPO_ROOT}/src/booksync/services/SyncOwner.cpp
  ${REPO_ROOT}/src/booksync/services/Finish.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp)
target_include_directories(BookSyncPhaseHttpTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_include_directories(BookSyncPhaseHttpTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_link_libraries(BookSyncPhaseHttpTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncPhaseHttpTest)

# CopyWorkspace uses the production fallible allocation helpers. Do not let a
# platform SDK's unrelated Memory.h satisfy this include on native hosts.
foreach(target BookSyncPhasePayloadTest BookSyncPhaseHttpTest)
  target_include_directories(${target} BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
endforeach()

# Optional real-server runner, invoked explicitly with an owned E2E fixture.
# libcurl is a host test dependency only; firmware uses its pinned SDK/HAL.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(BOOKSYNC_TEST_CURL QUIET IMPORTED_TARGET libcurl)
endif()
if(BOOKSYNC_TEST_CURL_FOUND)
  find_package(Threads REQUIRED)
  add_library(BookSyncE2EWorker OBJECT ${REPO_ROOT}/src/booksync/system/Worker.cpp)
  target_include_directories(BookSyncE2EWorker PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
  target_include_directories(BookSyncE2EWorker BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
  target_compile_definitions(BookSyncE2EWorker PRIVATE SIMULATOR)
  add_executable(BookSyncHostPhaseE2E HostE2E.cpp $<TARGET_OBJECTS:BookSyncE2EWorker>
    ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseHttp.cpp
    ${REPO_ROOT}/src/booksync/server/bookorbit/PhaseJson.cpp
    ${REPO_ROOT}/src/booksync/server/bookorbit/PhasePayload.cpp
    ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
    ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleMatch.cpp
    ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleProgress.cpp
    ${REPO_ROOT}/src/booksync/services/Account.cpp
    ${REPO_ROOT}/src/booksync/services/SyncOwner.cpp
    ${REPO_ROOT}/src/booksync/services/Finish.cpp
    ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
    ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
    ${REPO_ROOT}/src/booksync/storage/Identity.cpp
    ${REPO_ROOT}/src/booksync/system/Admission.cpp
    ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
  target_include_directories(BookSyncHostPhaseE2E PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
  target_include_directories(BookSyncHostPhaseE2E BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
  target_link_libraries(BookSyncHostPhaseE2E PRIVATE crosspoint_test_common PkgConfig::BOOKSYNC_TEST_CURL Threads::Threads)
endif()

# CopyWorkspace is a production header; do not accidentally resolve Apple's
# unrelated system Memory.h or rely on a different target's include search path.
foreach(target BookSyncPhasePayloadTest BookSyncPhaseHttpTest)
  target_include_directories(${target} BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
endforeach()
