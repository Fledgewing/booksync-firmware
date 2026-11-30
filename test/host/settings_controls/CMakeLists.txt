add_executable(BookSyncSettingsControlsTest SettingsControlsTest.cpp
  ${REPO_ROOT}/src/booksync/services/SettingsControls.cpp)
target_include_directories(BookSyncSettingsControlsTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncSettingsControlsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncSettingsControlsTest)
target_sources(BookSyncSettingsControlsTest PRIVATE
  ${REPO_ROOT}/src/booksync/ui/settings/DeviceControls.cpp ControlPanelTest.cpp)
