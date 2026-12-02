find_package(OpenSSL REQUIRED)
add_executable(BookSyncDustCaptureTest DustCaptureTest.cpp DustWorkerTest.cpp
 ${REPO_ROOT}/src/booksync/services/DustWorker.cpp
 ${REPO_ROOT}/src/booksync/services/PersonalReading.cpp
${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
${REPO_ROOT}/src/booksync/services/widgets/PersonalWidgets.cpp
 ${REPO_ROOT}/src/booksync/services/ReadingStats.cpp
 ${REPO_ROOT}/src/booksync/storage/PageJournal.cpp
 ${REPO_ROOT}/lib/uzlib/src/uzlib_checksums.c
 ${REPO_ROOT}/src/booksync/services/Clock.cpp
 ${REPO_ROOT}/src/booksync/reader/Capture.cpp
 ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
 ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp
 ${REPO_ROOT}/src/booksync/storage/Index.cpp
 ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
 ${REPO_ROOT}/src/booksync/services/DustCapture.cpp
 ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
 ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
 ${REPO_ROOT}/src/booksync/storage/Identity.cpp)
target_include_directories(BookSyncDustCaptureTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncDustCaptureTest PRIVATE crosspoint_test_common GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(BookSyncDustCaptureTest)

set_source_files_properties(${REPO_ROOT}/src/booksync/services/PersonalReading.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
target_include_directories(BookSyncDustCaptureTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/lib/uzlib/src)

get_target_property(dust_library_sources BookSyncIndexTest SOURCES)
list(FILTER dust_library_sources EXCLUDE REGEX "IndexTest.cpp$")
add_executable(BookSyncDustLibraryTest DustLibraryTest.cpp ${dust_library_sources})
target_compile_definitions(BookSyncDustLibraryTest PRIVATE SIMULATOR_DEVICE_X4_PRO=1)
target_include_directories(BookSyncDustLibraryTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(BookSyncDustLibraryTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/uzlib/src)
target_link_libraries(BookSyncDustLibraryTest PRIVATE crosspoint_test_common GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(BookSyncDustLibraryTest)

# The combined Library needs the same host capability/bitmap closure as Index.
target_include_directories(BookSyncDustLibraryTest PRIVATE ${REPO_ROOT}/include ${REPO_ROOT}/lib/GfxRenderer)
target_compile_definitions(BookSyncDustLibraryTest PRIVATE CROSSINK_APP_CAP_TOUCH=1 CROSSINK_APP_CAP_USB_DRIVE=1)
# Source properties are directory-scoped; retain FilePublish fault injection.
set_source_files_properties(${REPO_ROOT}/src/booksync/services/Library.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# Inherit the native seams required by the shared real Library source list.
get_target_property(detail_index_includes BookSyncIndexTest INCLUDE_DIRECTORIES)
target_include_directories(BookSyncDustLibraryTest BEFORE PRIVATE ${detail_index_includes})
