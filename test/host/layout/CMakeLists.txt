add_executable(BookSyncLayoutTest LayoutTest.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutEditor.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp
  ${REPO_ROOT}/src/booksync/storage/LayoutStore.cpp
  ${REPO_ROOT}/src/booksync/storage/SettingsGeneration.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncLayoutTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(BookSyncLayoutTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncLayoutTest)

add_test(NAME BookSyncFooterPolicy COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/footer_policy_test.py)
add_test(NAME BookSyncDeviceSizing COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/device_sizing_test.py)
foreach(check progress back memory)
  add_test(NAME BookSyncRefreshPresentation_${check} COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/refresh_presentation_test.py --check ${check})
endforeach()
add_test(NAME refresh_intent_contract
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/refresh_intent_test.py)

add_test(NAME refresh_input_routes
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/refresh_input_routes_test.py)

add_test(NAME catalog_index_repaint
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/catalog_index_repaint_test.py)
