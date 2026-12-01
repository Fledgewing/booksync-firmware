add_executable(BookSyncUpdateInstallTest UpdateInstallTest.cpp UpdateFlowTest.cpp UpdateDescriptorTest.cpp UpdateImageTest.cpp UpdateNativeTest.cpp UpdateFetchTest.cpp
  ${REPO_ROOT}/lib/hal/HalUpdateIo.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateStage.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateFetch.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateDescriptor.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateImage.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateProof.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateNative.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateFlow.cpp
  ${REPO_ROOT}/src/booksync/system/Update.cpp
  ${REPO_ROOT}/src/booksync/system/Diagnostics.cpp
  ${REPO_ROOT}/src/booksync/system/ReadingGate.cpp
  ${REPO_ROOT}/src/booksync/system/UpdatePick.cpp
  ${REPO_ROOT}/src/booksync/system/Version.cpp
  ${REPO_ROOT}/src/booksync/system/UpdateVerify.cpp
  ${REPO_ROOT}/src/booksync/system/Ed25519Verify.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/src/StreamingJsonParser.cpp
  ${REPO_ROOT}/src/booksync/system/Feed.cpp)
target_include_directories(BookSyncUpdateInstallTest PRIVATE ../file_publish/stubs ../update_verify/stubs
  ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/include)
target_link_libraries(BookSyncUpdateInstallTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncUpdateInstallTest)

find_package(OpenSSL REQUIRED)
target_link_libraries(BookSyncUpdateInstallTest PRIVATE OpenSSL::Crypto)

target_sources(BookSyncUpdateInstallTest PRIVATE UpdatePanelTest.cpp
  ${REPO_ROOT}/src/booksync/ui/updates/Panel.cpp)
