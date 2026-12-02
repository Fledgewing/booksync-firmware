add_executable(BookSyncBatteryWidgetTest BatteryTest.cpp WorkerTest.cpp HostTest.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
${REPO_ROOT}/src/booksync/ui/widgets/YearAgo.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Achievements.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Dust.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Buddy.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Highlight.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Sync.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Light.cpp
${REPO_ROOT}/src/booksync/ui/widgets/QuickControls.cpp
${REPO_ROOT}/src/booksync/ui/widgets/NextStop.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Library.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Lists.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Discover.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Recommended.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/services/BatteryWorker.cpp
  ${REPO_ROOT}/src/booksync/services/Battery.cpp
  ${REPO_ROOT}/src/booksync/services/BatteryCapture.cpp
  ${REPO_ROOT}/src/booksync/storage/BatteryJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncBatteryWidgetTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncBatteryWidgetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncBatteryWidgetTest)

# Compile the real Library under the X4 admission branch, independently of X3 Index tests.
get_target_property(battery_library_sources BookSyncIndexTest SOURCES)
list(REMOVE_AT battery_library_sources 0)
add_executable(BookSyncBatteryLibraryTest LibraryTest.cpp ${battery_library_sources})
target_compile_definitions(BookSyncBatteryLibraryTest PRIVATE SIMULATOR_DEVICE_X4_PRO=1)
target_include_directories(BookSyncBatteryLibraryTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/lib/uzlib/src)
target_include_directories(BookSyncBatteryLibraryTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${arduinojson_SOURCE_DIR}/src)
target_link_libraries(BookSyncBatteryLibraryTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncBatteryLibraryTest)

if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(BookSyncBatteryLibraryTest PRIVATE OpenSSL::Crypto)
endif()
# Select the host SHA implementation only; keep FilePublish's fault-injection branch.
set_source_files_properties(${REPO_ROOT}/src/booksync/services/PersonalReading.cpp
${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
${REPO_ROOT}/src/booksync/services/widgets/PersonalWidgets.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# These Pro Library executables reuse Index's sources, so also declare the
# native capability and bitmap include closure required by that source graph.
target_include_directories(BookSyncBatteryLibraryTest PRIVATE ${REPO_ROOT}/include ${REPO_ROOT}/lib/GfxRenderer)
target_compile_definitions(BookSyncBatteryLibraryTest PRIVATE CROSSINK_APP_CAP_TOUCH=1 CROSSINK_APP_CAP_USB_DRIVE=1)
# Source properties are directory-scoped; copying Index's source list does not
# copy this policy. Keep FilePublish on its real host fault-injection branch.
set_source_files_properties(${REPO_ROOT}/src/booksync/services/Library.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# These targets reuse Index's real Library sources and must inherit its native
# host seams as well; retained cover code remains compiled on both profiles.
get_target_property(detail_index_includes BookSyncIndexTest INCLUDE_DIRECTORIES)
target_include_directories(BookSyncBatteryLibraryTest BEFORE PRIVATE ${detail_index_includes})
