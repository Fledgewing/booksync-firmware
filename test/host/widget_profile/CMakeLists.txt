add_test(NAME BookSyncHomeCardDispatch COMMAND ${Python3_EXECUTABLE}
  ${CMAKE_CURRENT_SOURCE_DIR}/card_dispatch_test.py)

foreach(profile IN ITEMS Full C3)
  add_executable(BookSyncWidgetProfile${profile}Test ProfileTest.cpp
    ${REPO_ROOT}/src/booksync/ui/EditorAddRemove.cpp
    ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp)
  target_include_directories(BookSyncWidgetProfile${profile}Test PRIVATE ${REPO_ROOT}/src)
  target_compile_definitions(BookSyncWidgetProfile${profile}Test PRIVATE BOOKSYNC_WIDGET_C3=$<STREQUAL:${profile},C3>)
  target_link_libraries(BookSyncWidgetProfile${profile}Test PRIVATE crosspoint_test_common GTest::gtest_main)
  gtest_discover_tests(BookSyncWidgetProfile${profile}Test TEST_PREFIX "${profile}.")
endforeach()
add_executable(BookSyncWidgetTextHostTest TextHostTest.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp)
target_include_directories(BookSyncWidgetTextHostTest PRIVATE ${REPO_ROOT}/src)
target_compile_definitions(BookSyncWidgetTextHostTest PRIVATE BOOKSYNC_WIDGET_C3=1)
target_compile_options(BookSyncWidgetTextHostTest PRIVATE -O2)
target_link_libraries(BookSyncWidgetTextHostTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncWidgetTextHostTest)

# Explicit C3 opt-ins retain their card and dispatch behavior; excluding the
# default rich profile must not turn an enabled override into a null provider.
add_executable(BookSyncWidgetC3WordOverrideTest ../word_widget/HostTest.cpp
  ${REPO_ROOT}/src/booksync/services/Layout.cpp
  ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Continue.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Shelf.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Browse.cpp
  ${REPO_ROOT}/src/booksync/services/LayoutGeometry.cpp)
target_include_directories(BookSyncWidgetC3WordOverrideTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_compile_definitions(BookSyncWidgetC3WordOverrideTest PRIVATE BOOKSYNC_WIDGET_C3=1 BOOKSYNC_WIDGET_WORD=1)
target_compile_options(BookSyncWidgetC3WordOverrideTest PRIVATE -O2)
target_link_libraries(BookSyncWidgetC3WordOverrideTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncWidgetC3WordOverrideTest TEST_PREFIX "C3Override.")

# Shared personal storage must also compile with either individual feature,
# independently of statistics, achievements and the other personal feature.
foreach(feature IN ITEMS YEAR_AGO HIGHLIGHT)
  add_library(BookSyncWidgetC3${feature}Compile OBJECT ${REPO_ROOT}/src/booksync/ui/WidgetHost.cpp)
  target_include_directories(BookSyncWidgetC3${feature}Compile PRIVATE ${REPO_ROOT}/src)
  target_compile_definitions(BookSyncWidgetC3${feature}Compile PRIVATE BOOKSYNC_WIDGET_C3=1 BOOKSYNC_WIDGET_${feature}=1)
endforeach()
