add_executable(auth_provision_test test.cpp)
target_compile_definitions(auth_provision_test PRIVATE ESP_PLATFORM)
target_compile_options(auth_provision_test PRIVATE -UNDEBUG)
target_include_directories(auth_provision_test PRIVATE stubs)
add_test(NAME auth_provision_test COMMAND auth_provision_test)
add_test(NAME auth_provision_wiring
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/wiring_test.py)
add_test(NAME auth_provision_keys
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/keys_test.py)
