add_executable(BookSyncAchievementsWidgetTest AchievementsTest.cpp AchievementsHostTest.cpp
 ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
${REPO_ROOT}/src/booksync/ui/widgets/Battery.cpp
${REPO_ROOT}/src/booksync/ui/widgets/YearAgo.cpp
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
 ${REPO_ROOT}/src/booksync/services/widgets/AchievementsWorker.cpp
 ${REPO_ROOT}/src/booksync/services/widgets/Achievements.cpp
 ${REPO_ROOT}/src/booksync/ui/widgets/Achievements.cpp
 ${REPO_ROOT}/src/booksync/services/Clock.cpp
 ${REPO_ROOT}/src/booksync/services/Layout.cpp
 ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
 ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp)
target_include_directories(BookSyncAchievementsWidgetTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncAchievementsWidgetTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncAchievementsWidgetTest)

# Reuse the exact concrete Library source graph while keeping this profile's
# admission and assertions independent from the retained X3 Index suite.
get_target_property(award_library_sources BookSyncIndexTest SOURCES)
list(FILTER award_library_sources EXCLUDE REGEX "IndexTest.cpp$")
add_executable(BookSyncAchievementsLibraryTest AchievementsLibraryTest.cpp ${award_library_sources})
target_compile_definitions(BookSyncAchievementsLibraryTest PRIVATE SIMULATOR_DEVICE_X4_PRO=1)
target_include_directories(BookSyncAchievementsLibraryTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(BookSyncAchievementsLibraryTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/uzlib/src)
target_link_libraries(BookSyncAchievementsLibraryTest PRIVATE crosspoint_test_common GTest::gtest_main)
set_source_files_properties(${REPO_ROOT}/src/booksync/services/PersonalReading.cpp
${REPO_ROOT}/src/booksync/services/widgets/BookList.cpp
${REPO_ROOT}/src/booksync/services/widgets/Library.cpp
${REPO_ROOT}/src/booksync/services/widgets/Lists.cpp
${REPO_ROOT}/src/booksync/services/widgets/PersonalWidgets.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)
if(NOT APPLE)
 find_package(OpenSSL REQUIRED)
 target_link_libraries(BookSyncAchievementsLibraryTest PRIVATE OpenSSL::Crypto)
endif()
gtest_discover_tests(BookSyncAchievementsLibraryTest)

# These Pro Library executables reuse Index's sources, so also declare the
# native capability and bitmap include closure required by that source graph.
target_include_directories(BookSyncAchievementsLibraryTest PRIVATE ${REPO_ROOT}/include ${REPO_ROOT}/lib/GfxRenderer)
target_compile_definitions(BookSyncAchievementsLibraryTest PRIVATE CROSSINK_APP_CAP_TOUCH=1 CROSSINK_APP_CAP_USB_DRIVE=1)
# Source properties are directory-scoped; copying Index's source list does not
# copy this policy. Keep FilePublish on its real host fault-injection branch.
set_source_files_properties(${REPO_ROOT}/src/booksync/services/Library.cpp PROPERTIES COMPILE_DEFINITIONS SIMULATOR)

# Carry the real Index source graph's target-local EPUB/filesystem seams too.
get_target_property(copied_index_includes BookSyncIndexTest INCLUDE_DIRECTORIES)
target_include_directories(BookSyncAchievementsLibraryTest BEFORE PRIVATE ${copied_index_includes})
