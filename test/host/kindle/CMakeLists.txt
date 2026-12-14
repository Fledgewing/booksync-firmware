cmake_minimum_required(VERSION 3.16)
project(kindle_foundation LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(REPO_ROOT "../../.." ABSOLUTE)
enable_testing()
add_library(kindle_foundation
  ${REPO_ROOT}/host/kindle/platform/HalStorage.cpp
  ${REPO_ROOT}/host/kindle/ipc/Protocol.cpp
  ${REPO_ROOT}/host/kindle/ipc/SocketServer.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/Index.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/SyncOwner.cpp
  ${REPO_ROOT}/src/booksync/services/Finish.cpp)
target_include_directories(kindle_foundation PUBLIC ${REPO_ROOT}/host/kindle/platform ${REPO_ROOT}/host/kindle/ipc ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_compile_definitions(kindle_foundation PRIVATE BOOKSYNC_POSIX=1)
target_compile_options(kindle_foundation PRIVATE -Wall -Wextra -Werror -pedantic -fno-exceptions)
add_executable(FoundationTest FoundationTest.cpp)
target_link_libraries(FoundationTest PRIVATE kindle_foundation)
target_compile_options(FoundationTest PRIVATE -Wall -Wextra -Werror -pedantic)
foreach(case storage short_io faults crashes generations journal paths lock owner phases clock codec ipc restart timeout uncertain capacity)
  add_test(NAME kindle_${case} COMMAND FoundationTest ${case})
endforeach()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME kindle_source_guard COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/source_guard.py)

set_tests_properties(kindle_crashes kindle_generations PROPERTIES TIMEOUT 30)
