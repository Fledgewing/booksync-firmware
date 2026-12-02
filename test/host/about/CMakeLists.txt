add_executable(BookSyncAboutTest AboutTest.cpp
  ${REPO_ROOT}/src/booksync/system/AboutRuntime.cpp
  ${REPO_ROOT}/lib/DeviceInfo/AboutDiagnostics.cpp
  ${REPO_ROOT}/src/booksync/ui/settings/About.cpp)
target_include_directories(BookSyncAboutTest PRIVATE stubs ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/DeviceInfo ${REPO_ROOT}/lib/AppVersion ${REPO_ROOT}/lib/SupportInfo ../file_publish/stubs)
target_link_libraries(BookSyncAboutTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncAboutTest)
add_test(NAME BookSyncOwnedSettingsRoutes
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_routes.py)
