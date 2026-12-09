add_executable(BookSyncIndexTest IndexTest.cpp
  ${REPO_ROOT}/src/booksync/storage/Index.cpp
  ${REPO_ROOT}/src/booksync/storage/SettingsGeneration.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/services/DeviceIndex.cpp
  ${REPO_ROOT}/src/booksync/services/ReadModel.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/reader/Capture.cpp
  ${REPO_ROOT}/src/booksync/reader/IdentityClaim.cpp
  ${REPO_ROOT}/src/booksync/reader/CaptureBinding.cpp
  ${REPO_ROOT}/src/booksync/reader/Locator.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/services/NativeHistory.cpp
  ${REPO_ROOT}/src/booksync/storage/NativeArchive.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/storage/LayoutStore.cpp
  ${REPO_ROOT}/src/booksync/services/Queries.cpp
  ${REPO_ROOT}/src/booksync/services/QueryDirectory.cpp
  ${REPO_ROOT}/src/booksync/storage/BrowseIndex.cpp
  ${REPO_ROOT}/src/booksync/storage/ProjectionStore.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Goal.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Forecast.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/StatsWorker.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Year.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Monthly.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/When.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Records.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Today.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Pages.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Week.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Streak.cpp
  ${REPO_ROOT}/src/booksync/services/ReadingStats.cpp
  ${REPO_ROOT}/src/booksync/storage/PageJournal.cpp
  ${REPO_ROOT}/src/booksync/services/NativePersonalSource.cpp
  ${REPO_ROOT}/src/booksync/services/SavedNativePassages.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Highlight.cpp
  ${REPO_ROOT}/src/booksync/services/PersonalWorker.cpp
  ${REPO_ROOT}/src/booksync/services/NativeYearAgo.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/PersonalWidgets.cpp
  ${REPO_ROOT}/src/booksync/services/PersonalReading.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/lib/uzlib/src/uzlib_checksums.c
  ${REPO_ROOT}/src/booksync/services/DeviceBridge.cpp
  ${REPO_ROOT}/src/booksync/services/DustWorker.cpp
  ${REPO_ROOT}/src/booksync/services/DustCapture.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/services/WordWorker.cpp
  ${REPO_ROOT}/src/booksync/services/LookupPool.cpp
  ${REPO_ROOT}/src/booksync/services/LookupHistorySource.cpp
  ${REPO_ROOT}/src/booksync/services/SavedLookupPoolSource.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Buddy.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/NextStop.cpp
  ${REPO_ROOT}/src/booksync/reader/ChapterCapture.cpp
  ${REPO_ROOT}/src/booksync/services/SavedChanges.cpp
  ${REPO_ROOT}/src/booksync/services/BookRemoval.cpp
  ${REPO_ROOT}/src/booksync/services/BookStatus.cpp
  ${REPO_ROOT}/src/booksync/services/BookFileAccess.cpp
  ${REPO_ROOT}/src/booksync/services/Finish.cpp
  ${REPO_ROOT}/src/booksync/services/Acquisition.cpp
  ${REPO_ROOT}/src/booksync/services/Library.cpp
  ${REPO_ROOT}/src/booksync/services/Connections.cpp
  ${REPO_ROOT}/src/booksync/services/AccountSignIn.cpp
  ${REPO_ROOT}/src/booksync/services/Account.cpp
  ${REPO_ROOT}/src/booksync/services/Recovery.cpp
  ${REPO_ROOT}/src/booksync/storage/RecoveryStore.cpp
  ${REPO_ROOT}/src/booksync/services/BatteryWorker.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/services/Battery.cpp
  ${REPO_ROOT}/src/booksync/services/BatteryCapture.cpp
  ${REPO_ROOT}/src/booksync/storage/BatteryJournal.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/Reminders.cpp
  ${REPO_ROOT}/src/booksync/services/RemindersFacade.cpp
  ${REPO_ROOT}/src/booksync/services/Delivery.cpp
  ${REPO_ROOT}/src/booksync/services/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Achievements.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/AchievementsWorker.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Sync.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/QuickControls.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Clock.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Moon.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Glyph.cpp
  ${REPO_ROOT}/src/booksync/services/SdIndexSource.cpp)
# Exercise the real Library composition, including its cover worker. Native
# EPUB cache lookup and file classification stop at target-local host seams;
# do not pull the EPUB parser, Arduino filesystem helpers or board drivers in.
# Do not define X3 capability macros to compile the native cover code out.
target_compile_definitions(BookSyncIndexTest PRIVATE
  CROSSINK_APP_CAP_TOUCH=0 CROSSINK_APP_CAP_USB_DRIVE=0)
target_include_directories(BookSyncIndexTest BEFORE PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/host/file_publish/stubs
  ${REPO_ROOT}/lib/Memory)
target_include_directories(BookSyncIndexTest PRIVATE
  ${REPO_ROOT}/include
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/uzlib/src)
target_link_libraries(BookSyncIndexTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncIndexTest)

if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(BookSyncIndexTest PRIVATE OpenSSL::Crypto)
endif()

set_source_files_properties(${REPO_ROOT}/src/booksync/services/PersonalReading.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# Native host capabilities are explicit; cache-root resolution is injected by
# the native composition binding, while decoding uses the real bitmap palette.
target_include_directories(BookSyncIndexTest PRIVATE ${REPO_ROOT}/include ${REPO_ROOT}/lib/GfxRenderer)
target_compile_definitions(BookSyncIndexTest PRIVATE CROSSINK_APP_CAP_TOUCH=0 CROSSINK_APP_CAP_USB_DRIVE=0)

# Exercise the same Library/decoder source closure with an S3-sized bitmap.
# IndexTest retains its X3 profile and existing assertions.
get_target_property(native_cover_sources BookSyncIndexTest SOURCES)
list(REMOVE_ITEM native_cover_sources IndexTest.cpp)
add_executable(BookSyncNativeCoverTest CoverWorkerTest.cpp ${native_cover_sources})
target_include_directories(BookSyncNativeCoverTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(BookSyncNativeCoverTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src
  ${REPO_ROOT}/include ${REPO_ROOT}/lib/GfxRenderer ${REPO_ROOT}/lib/uzlib/src)
target_compile_definitions(BookSyncNativeCoverTest PRIVATE SIMULATOR_DEVICE_X4_CLASSIC=1
  FREEINK_FB_PSRAM=1 CROSSINK_APP_CAP_TOUCH=0 CROSSINK_APP_CAP_USB_DRIVE=0)
target_link_libraries(BookSyncNativeCoverTest PRIVATE crosspoint_test_common GTest::gtest_main)
if(NOT APPLE)
  target_link_libraries(BookSyncNativeCoverTest PRIVATE OpenSSL::Crypto)
endif()
gtest_discover_tests(BookSyncNativeCoverTest)

# Only Library needs simulator allocation/capability policy. FilePublish must
# retain the host HAL volume barrier, not the simulator POSIX directory barrier.
set_source_files_properties(${REPO_ROOT}/src/booksync/services/Library.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
