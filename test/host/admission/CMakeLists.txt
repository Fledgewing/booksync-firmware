add_executable(AdmissionTest AdmissionTest.cpp
  ${REPO_ROOT}/src/booksync/system/Admission.cpp
  ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_include_directories(AdmissionTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
target_link_libraries(AdmissionTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AdmissionTest)
add_executable(AdmissionMemoryTest MemoryTest.cpp
  ${REPO_ROOT}/src/booksync/system/Memory.cpp ${REPO_ROOT}/tailnet/shim/TailnetTlsMem.c)
target_compile_definitions(AdmissionMemoryTest PRIVATE ARDUINO_ARCH_ESP32=1 FREEINK_FB_PSRAM=1 FREEINK_NET_WOLFSSL=1)
target_include_directories(AdmissionMemoryTest PRIVATE stubs ${REPO_ROOT}/src)
target_link_libraries(AdmissionMemoryTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AdmissionMemoryTest)
add_test(NAME AdmissionStackContract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stack_contract.py)
add_executable(AdmissionWorkerTest WorkerTest.cpp
  ${REPO_ROOT}/src/booksync/system/Worker.cpp ${REPO_ROOT}/src/booksync/system/Admission.cpp
  ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_compile_definitions(AdmissionWorkerTest PRIVATE ARDUINO_ARCH_ESP32=1)
target_include_directories(AdmissionWorkerTest PRIVATE stubs ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
target_link_libraries(AdmissionWorkerTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AdmissionWorkerTest)

add_executable(AdmissionC3MemoryTest MemoryTest.cpp
  ${REPO_ROOT}/src/booksync/system/Memory.cpp ${REPO_ROOT}/tailnet/shim/TailnetTlsMem.c)
target_compile_definitions(AdmissionC3MemoryTest PRIVATE ARDUINO_ARCH_ESP32=1 FREEINK_FB_PSRAM=0 FREEINK_NET_WOLFSSL=1)
target_include_directories(AdmissionC3MemoryTest PRIVATE stubs ${REPO_ROOT}/src)
target_link_libraries(AdmissionC3MemoryTest PRIVATE GTest::gtest_main)
gtest_discover_tests(AdmissionC3MemoryTest)

add_executable(PacketMemoryTest PacketMemoryTest.cpp ${REPO_ROOT}/tailnet/shim/TailnetPacketMemory.c)
target_compile_definitions(PacketMemoryTest PRIVATE BOOKSYNC_PACKET_FIXED=1 FREEINK_FB_PSRAM=1)
target_include_directories(PacketMemoryTest PRIVATE stubs ${REPO_ROOT}/tailnet/shim)
target_link_libraries(PacketMemoryTest PRIVATE GTest::gtest_main)
gtest_discover_tests(PacketMemoryTest)

add_test(NAME PacketSourceContract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/packet_source_test.py)

add_executable(NetworkSequenceTest NetworkSequenceTest.cpp
  ${REPO_ROOT}/src/booksync/system/Admission.cpp ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_include_directories(NetworkSequenceTest PRIVATE network_stubs ${REPO_ROOT} ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim)
target_link_libraries(NetworkSequenceTest PRIVATE GTest::gtest_main)
gtest_discover_tests(NetworkSequenceTest)

add_test(NAME PendingNavigationDispatch COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/navigation_dispatch_test.py)
add_test(NAME BackgroundSyncIdleSleep COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/background_sleep_test.py)
add_test(NAME WifiBufferBudget COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/wifi_budget_test.py)
add_test(NAME WifiRxOwnership COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/wifi_rx_ownership_test.py)
add_test(NAME RefreshMetrics COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/refresh_metrics_test.py)
add_test(NAME FatFreeCount COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/fat_free_count_test.py)

add_test(NAME TailnetTeardown COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tailnet_teardown_test.py)
add_test(NAME TailnetTaskBudget COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tailnet_task_budget_test.py)
add_test(NAME EmptySweepBudget COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../catalog_jobs/empty_sweep_budget_test.py)
add_test(NAME BackfillCancel COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../catalog_jobs/backfill_cancel_test.py)

add_test(NAME HomeNetworkCache COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/home_cache_test.py)
add_test(NAME TailnetControlWait COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tailnet_control_wait_test.py)
add_test(NAME NativePhaseBudget COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../catalog_jobs/native_phase_budget_test.py)

add_test(NAME FramebufferControlLifetime COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/frame_restore_test.py)
add_test(NAME LentFramebufferRange COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/lent_range_test.py)
add_test(NAME HomeWorkspacePools COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/home_workspace_pool_test.py)

add_test(NAME NetworkFramebufferBinding COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/framebuffer_binding_test.py)
add_test(NAME NetworkPersistentWarmup COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/network_warmup_test.py)
add_test(NAME NetworkTimerRehome COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/network_timer_rehome_test.py)
add_test(NAME NetworkTcpRelease COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/network_tcp_release_test.py)
