add_executable(tailnet_lock lwip_lock_test.c ${REPO_ROOT}/tailnet/shim/TailnetLwipLock.c)
target_include_directories(tailnet_lock PRIVATE stubs)
add_test(NAME TailnetLock COMMAND tailnet_lock)
add_executable(tailnet_resolver resolver_test.cpp ${REPO_ROOT}/tailnet/shim/TailnetResolver.cpp)
target_include_directories(tailnet_resolver PRIVATE stubs ${REPO_ROOT}/tailnet/shim)
add_test(NAME TailnetResolver COMMAND tailnet_resolver)
add_executable(tailnet_lease lease_test.cpp ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp)
target_include_directories(tailnet_lease PRIVATE ${REPO_ROOT}/tailnet/shim)
add_test(NAME TailnetLease COMMAND tailnet_lease)
# Assertions are test checks, including in the host suite's Release builds.
foreach(target tailnet_lock tailnet_resolver tailnet_lease)
  target_compile_options(${target} PRIVATE -UNDEBUG)
endforeach()

add_test(NAME TailnetIdentity COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/identity_test.py)

add_executable(tailnet_session_window session_window_test.cpp)
target_include_directories(tailnet_session_window PRIVATE ${REPO_ROOT}/tailnet/shim)
target_compile_options(tailnet_session_window PRIVATE -UNDEBUG)
add_test(NAME TailnetSessionWindow COMMAND tailnet_session_window)

add_test(NAME FirmwareLogPrivacy COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/log_privacy_test.py)

add_test(NAME SecureNetResourceFailure COMMAND ${Python3_EXECUTABLE}
  ${REPO_ROOT}/freeink-sdk/libs/network/SecureNet/test/host/test_resource_failure.py)

add_test(NAME TailnetTunnelWait COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tunnel_wait_test.py)
add_test(NAME TailnetSessionProof COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/session_proof_test.py)
add_test(NAME TailnetRouteSources COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/route_sources_test.py)

add_test(NAME TailnetPublicEvents COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/public_events_test.py)
add_test(NAME TailnetRelayQueueKeepsHandshakes COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/derp_handshake_queue_test.py)

add_test(NAME TailnetPathRoam COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/path_roam_test.py)
add_test(NAME TailnetRecovery COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/recovery_test.py)
add_test(NAME TailnetEndpointTrust COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/endpoint_trust_test.py)

add_test(NAME TailnetWifiLink COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/wifi_link_test.py)
