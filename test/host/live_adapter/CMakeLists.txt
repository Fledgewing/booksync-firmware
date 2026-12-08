add_executable(BookSyncLiveAdapterTest LiveAdapterTest.cpp OfflineAccount.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LiveAdapter.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AuthRejection.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementSummary.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementCache.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Auth.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Catalog.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp)
target_include_directories(BookSyncLiveAdapterTest PRIVATE ../file_publish/stubs
  ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
set_source_files_properties(${REPO_ROOT}/src/booksync/server/bookorbit/Auth.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
target_link_libraries(BookSyncLiveAdapterTest PRIVATE GTest::gtest_main ArduinoJson)
if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(BookSyncLiveAdapterTest PRIVATE OpenSSL::Crypto)
endif()
gtest_discover_tests(BookSyncLiveAdapterTest)

add_executable(BookSyncHttpTest HttpTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/Http.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/PhasePayload.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/NativeTrust.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/TransportTrust.cpp
  ${REPO_ROOT}/src/booksync/system/Admission.cpp
  ${REPO_ROOT}/tailnet/shim/TailnetNetPhase.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp)
target_include_directories(BookSyncHttpTest PRIVATE ../file_publish/stubs
  ${REPO_ROOT}/freeink-sdk/libs/network/SecureNet/test/host/stubs
  ${REPO_ROOT}/freeink-sdk/libs/network/SecureNet/include
  ${REPO_ROOT}/src ${REPO_ROOT}/tailnet/shim ${REPO_ROOT}/lib/Memory)
target_compile_definitions(BookSyncHttpTest PRIVATE FREEINK_NET_RESOURCE_EVIDENCE BOOKSYNC_REFRESH_PROFILE=1)
target_link_libraries(BookSyncHttpTest PRIVATE GTest::gtest_main)
target_compile_definitions(BookSyncHttpTest PRIVATE FREEINK_NET_HOSTNAME_EVIDENCE=1)
gtest_discover_tests(BookSyncHttpTest)

# Other retained host suites install simplified Memory stubs globally. This
# production HAL test needs the real fallible allocation helpers.
target_include_directories(BookSyncHttpTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)

find_package(OpenSSL REQUIRED)
target_link_libraries(BookSyncHttpTest PRIVATE OpenSSL::Crypto)

# Exercise the updater over the same production HTTP parser and sole F11 worker.
target_sources(BookSyncHttpTest PRIVATE UpdateNetworkTest.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateNetwork.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateFetch.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateStage.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateProof.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateDescriptor.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateImage.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateVerify.cpp
  ${REPO_ROOT}/src/booksync/system/Ed25519Verify.cpp
  ${REPO_ROOT}/src/booksync/system/UpdatePick.cpp
  ${REPO_ROOT}/src/booksync/system/Version.cpp
  ${REPO_ROOT}/src/booksync/system/Feed.cpp
  ${REPO_ROOT}/src/booksync/system/Worker.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/src/StreamingJsonParser.cpp)
target_compile_definitions(BookSyncHttpTest PRIVATE SIMULATOR FREEINK_FB_PSRAM=1)
target_include_directories(BookSyncHttpTest PRIVATE ${REPO_ROOT}/lib/miniz/src)
target_sources(BookSyncHttpTest PRIVATE ${REPO_ROOT}/lib/miniz/src/GzipStream.cpp
  ${REPO_ROOT}/lib/miniz/src/miniz_impl.c)
target_include_directories(BookSyncHttpTest PRIVATE ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/include)

target_sources(BookSyncHttpTest PRIVATE UpdateRuntimeTest.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateRuntime.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateEmbedded.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateNative.cpp
  ${REPO_ROOT}/src/booksync/system/Update.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateFlow.cpp
  ${REPO_ROOT}/src/booksync/system/Diagnostics.cpp
  ${REPO_ROOT}/src/booksync/system/ReadingGate.cpp)
# This target uses the shared in-memory card's faultable durability barrier;
# the native firmware scenarios separately use actual POSIX directory barriers.
set_property(SOURCE ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp APPEND PROPERTY COMPILE_OPTIONS -USIMULATOR)

# Exercise the shipping out-of-line HAL body with the faultable SDK transport.
target_sources(BookSyncHttpTest PRIVATE ${REPO_ROOT}/lib/hal/HalHttp.cpp)
target_compile_definitions(BookSyncHttpTest PRIVATE HAL_HTTP_OUT_OF_LINE)
add_test(NAME BookSyncCopyErrorPolicy COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/copy_error_test.py)
