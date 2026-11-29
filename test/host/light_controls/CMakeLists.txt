add_executable(BookSyncLightControlsTest LightControlsTest.cpp
  ${REPO_ROOT}/src/booksync/services/DeviceBridge.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/QuickControls.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/QuickControls.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp)
target_include_directories(BookSyncLightControlsTest PRIVATE ${REPO_ROOT}/src ../file_publish/stubs)
target_link_libraries(BookSyncLightControlsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncLightControlsTest)
