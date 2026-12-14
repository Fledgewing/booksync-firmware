cmake_minimum_required(VERSION 3.19)
project(booksync_kindle LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(REPO_ROOT "../.." ABSOLUTE)
set(WOLFSSL_ROOT "${REPO_ROOT}/.pio/libdeps/default/Arduino-wolfSSL/src" CACHE PATH "Already-local wolfSSL 5.7.2 source")
if(NOT EXISTS "${WOLFSSL_ROOT}/wolfssl/version.h")
  message(FATAL_ERROR "Supply an already-local WOLFSSL_ROOT; downloads are forbidden")
endif()
file(READ "${WOLFSSL_ROOT}/wolfssl/version.h" WOLF_VERSION)
if(NOT WOLF_VERSION MATCHES "LIBWOLFSSL_VERSION_STRING \"5.7.2\"")
  message(FATAL_ERROR "Expected wolfSSL 5.7.2")
endif()
file(GLOB WOLF_CRYPTO "${WOLFSSL_ROOT}/wolfcrypt/src/*.c")
list(FILTER WOLF_CRYPTO EXCLUDE REGEX "/(evp|misc)\\.c$")
add_library(kindle_wolfssl STATIC ${WOLF_CRYPTO}
  ${WOLFSSL_ROOT}/src/ssl.c ${WOLFSSL_ROOT}/src/tls.c ${WOLFSSL_ROOT}/src/tls13.c
  ${WOLFSSL_ROOT}/src/internal.c ${WOLFSSL_ROOT}/src/keys.c ${WOLFSSL_ROOT}/src/wolfio.c)
target_include_directories(kindle_wolfssl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/crypto ${WOLFSSL_ROOT})
target_compile_definitions(kindle_wolfssl PUBLIC WOLFSSL_USER_SETTINGS _FILE_OFFSET_BITS=64)
add_subdirectory(${REPO_ROOT}/test/host/kindle foundation)
target_compile_definitions(kindle_foundation PUBLIC _FILE_OFFSET_BITS=64)
add_library(kindle_runtime
  library/Value.cpp library/Tailnet.cpp library/Progress.cpp library/Bridge.cpp runtime/Supervisor.cpp
  ${REPO_ROOT}/src/booksync/storage/ProjectionStore.cpp
  ${REPO_ROOT}/src/booksync/storage/SourcePaths.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/storage/PositionStore.cpp
  ${REPO_ROOT}/src/booksync/storage/LocalReading.cpp
  ${REPO_ROOT}/src/booksync/services/Queries.cpp
  ${REPO_ROOT}/src/booksync/services/QueryDirectory.cpp
  ${REPO_ROOT}/src/booksync/storage/BrowseIndex.cpp
  ${REPO_ROOT}/src/booksync/services/PositionPolicy.cpp
  ${REPO_ROOT}/src/booksync/services/ProgressView.cpp
  runtime/Vault.cpp runtime/Http.cpp runtime/Library.cpp
  server/bookorbit/Adapter.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Catalog.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp)
target_include_directories(kindle_runtime PUBLIC runtime library ${REPO_ROOT}/lib/Memory)
target_link_libraries(kindle_runtime PUBLIC kindle_foundation kindle_wolfssl)
target_compile_definitions(kindle_runtime PUBLIC BOOKSYNC_POSIX=1)
target_compile_options(kindle_runtime PRIVATE -Wall -Wextra -Werror -fno-exceptions)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_executable(VaultTest ${REPO_ROOT}/test/host/kindle/runtime/VaultTest.cpp)
target_link_libraries(VaultTest PRIVATE kindle_runtime)
add_test(NAME kindle_vault COMMAND VaultTest)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(THREADS_PREFER_PTHREAD_FLAG ON)
  target_link_libraries(kindle_runtime PUBLIC rt)
endif()
find_package(Threads REQUIRED)
target_link_libraries(kindle_runtime PUBLIC Threads::Threads)


execute_process(COMMAND ${Python3_EXECUTABLE} -c
  "import os,sys;from pathlib import Path;sys.path.insert(0,sys.argv[1]);from identity import identity;p=os.getenv('BOOKSYNC_VERSION_FILE');print(identity(Path(p) if p else None,os.getenv('BOOKSYNC_RELEASE_TAG',''),os.getenv('BOOKSYNC_TEST_RUN','1'))[0])"
  "${REPO_ROOT}/tools/version" OUTPUT_VARIABLE SHARED_PRODUCT OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set(BOOKSYNC_PRODUCT "${SHARED_PRODUCT}")
add_executable(booksyncd runtime/Main.cpp ${REPO_ROOT}/src/booksync/system/Version.cpp)
target_compile_definitions(booksyncd PRIVATE BOOKSYNC_VERSION="${BOOKSYNC_PRODUCT}")
target_link_libraries(booksyncd PRIVATE kindle_runtime)
target_compile_options(booksyncd PRIVATE -Wall -Wextra -Werror -fno-exceptions)
target_compile_options(VaultTest PRIVATE -UNDEBUG)
add_executable(HttpTest ${REPO_ROOT}/test/host/kindle/runtime/HttpTest.cpp)
target_link_libraries(HttpTest PRIVATE kindle_runtime)
target_compile_options(HttpTest PRIVATE -UNDEBUG)
add_test(NAME kindle_http_faults COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/host/kindle/runtime/http_faults.py $<TARGET_FILE:HttpTest> ${CMAKE_CURRENT_BINARY_DIR})
add_executable(ReaderLibraryTest ${REPO_ROOT}/test/host/kindle/runtime/LibraryTest.cpp)
target_link_libraries(ReaderLibraryTest PRIVATE kindle_runtime)
target_compile_options(ReaderLibraryTest PRIVATE -UNDEBUG)
add_test(NAME kindle_other_adapter_ipc COMMAND ReaderLibraryTest)

add_test(NAME kindle_daemon_e2e COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/host/kindle/server/bookorbit/daemon_e2e.py $<TARGET_FILE:booksyncd> ${CMAKE_CURRENT_BINARY_DIR} ${BOOKSYNC_PRODUCT})

add_executable(SupervisorTest ${REPO_ROOT}/test/host/kindle/runtime/SupervisorTest.cpp)
target_link_libraries(SupervisorTest PRIVATE kindle_runtime)
add_test(NAME kindle_supervisor COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/host/kindle/runtime/supervisor_test.py $<TARGET_FILE:SupervisorTest>)

add_executable(TailnetTest ${REPO_ROOT}/test/host/kindle/runtime/TailnetTest.cpp)
target_link_libraries(TailnetTest PRIVATE kindle_runtime)
target_compile_options(TailnetTest PRIVATE -UNDEBUG)
add_test(NAME kindle_tailnet_ipc COMMAND TailnetTest)
