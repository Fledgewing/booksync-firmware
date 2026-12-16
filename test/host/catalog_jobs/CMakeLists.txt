add_executable(CatalogJobsTest CatalogJobsTest.cpp DeltaRefreshTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/DeltaRefresh.cpp
  ${REPO_ROOT}/src/booksync/services/CatalogJobs.cpp
  ${REPO_ROOT}/src/booksync/services/CatalogSource.cpp
  ${REPO_ROOT}/src/booksync/services/Delivery.cpp
  ${REPO_ROOT}/src/booksync/services/ReadModel.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/storage/ProjectionStore.cpp
  ${REPO_ROOT}/src/booksync/storage/Index.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/system/Admission.cpp
  ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_include_directories(CatalogJobsTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
target_link_libraries(CatalogJobsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(CatalogJobsTest)

add_test(NAME BookSyncCheckpointResume COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/checkpoint_resume_test.py)
add_test(NAME BookSyncHomeSyncRestore COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/home_sync_restore_test.py)
add_test(NAME BookSyncPreparationCancel COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/preparation_cancel_test.py)
add_test(NAME BookSyncPhaseZeroFailure COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/phase0_failure_test.py)

add_test(NAME BookSyncRefreshSdModel COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_sd_model.py)
add_test(NAME BookSyncRefreshReservation COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_reservation_test.py)
add_test(NAME BookSyncEmulatorRefreshStartup COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/emu_refresh_start_test.py)
add_test(NAME BookSyncRefreshAdmissionPause COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_admission_pause_test.py)
add_test(NAME BookSyncRefreshLibraryPark COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_library_park_test.py)
target_sources(CatalogJobsTest PRIVATE RefreshLifecycleTest.cpp)
add_test(NAME BookSyncRefreshResume COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_round4_benchmark.py --resume)
add_test(NAME BookSyncRefreshCappedPause COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_round4_benchmark.py --cap 24576)
foreach(item preparation progress quarantine)
  add_test(NAME BookSyncRefreshIntegration_${item} COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/refresh_integration_contract_test.py --item ${item})
endforeach()

add_test(NAME BookSyncRefreshRejectedStage COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_round4_benchmark.py --rejected-stage)

add_test(NAME BookSyncRefreshCompactBudget COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/refresh_round4_benchmark.py --budget)

target_compile_definitions(CatalogJobsTest PRIVATE REFRESH_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_test(NAME BookSyncDeltaFixtureTransport COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/fixture_transport_test.py)

add_test(NAME BookSyncCatalogRefreshPolicy COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/catalog_refresh_policy_test.py)
