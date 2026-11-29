add_executable(NativeAnnotationRecordTest AnnotationRecordTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp)
target_include_directories(NativeAnnotationRecordTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationRecordTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NativeAnnotationRecordTest)
add_test(NAME NativeAnnotationRecoveryReader COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/recovery_test.py)
add_executable(NativeAnnotationSpoolTest AnnotationSpoolTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationSpool.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/reader/Capture.cpp
  ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
  ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp)
target_include_directories(NativeAnnotationSpoolTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeAnnotationSpoolTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationSpoolTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NativeAnnotationSpoolTest)
add_executable(NativeAnnotationApplicationTest AnnotationApplicationTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationApplication.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationSpool.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/reader/Capture.cpp
  ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
  ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp)
target_include_directories(NativeAnnotationApplicationTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeAnnotationApplicationTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationApplicationTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NativeAnnotationApplicationTest)
find_package(OpenSSL REQUIRED)
add_executable(NativeAnnotationWorkspaceTest AnnotationWorkspaceTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationWorkspaceSD.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/NativeCaptureGate.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleMatch.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleProgress.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/LifecycleState.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationApplication.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationSpool.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/reader/Capture.cpp
  ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
  ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp)
target_include_directories(NativeAnnotationWorkspaceTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeAnnotationWorkspaceTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationWorkspaceTest PRIVATE crosspoint_test_common GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(NativeAnnotationWorkspaceTest)
add_executable(NativeAnnotationReplicaTest AnnotationReplicaTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationReplica.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/AnnotationRecord.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(NativeAnnotationReplicaTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeAnnotationReplicaTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationReplicaTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NativeAnnotationReplicaTest)
add_executable(NativeAnnotationLedgerTest NativeAnnotationLedgerTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/NativeAnnotationLedger.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(NativeAnnotationLedgerTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeAnnotationLedgerTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeAnnotationLedgerTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(NativeAnnotationLedgerTest)
