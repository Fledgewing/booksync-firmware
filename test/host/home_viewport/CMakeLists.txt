add_executable(BookSyncHomeViewportTest HomeViewportTest.cpp HomeCardsTest.cpp WidgetCopyTest.cpp WidgetFocusTest.cpp WidgetChromeTest.cpp WidgetChromeLayoutsTest.cpp WidgetDetailsTest.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Battery.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Word.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Buddy.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Achievements.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Dust.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/YearAgo.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Highlight.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Light.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Sync.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Clock.cpp)
# A clean host checkout has no PlatformIO-generated I18nKeys.h. Generate the
# complete key table in this build tree, independently of firmware profiles.
set(HOST_I18N_DIR ${CMAKE_CURRENT_BINARY_DIR}/i18n)
add_custom_command(OUTPUT ${HOST_I18N_DIR}/I18nKeys.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${HOST_I18N_DIR}
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/gen_i18n.py
    ${REPO_ROOT}/lib/I18n/translations ${HOST_I18N_DIR} --builtin-langs en
  DEPENDS ${REPO_ROOT}/scripts/gen_i18n.py ${REPO_ROOT}/lib/I18n/translations/english.yaml
    ${REPO_ROOT}/lib/I18n/languages.json
  BYPRODUCTS ${HOST_I18N_DIR}/I18nStrings.h ${HOST_I18N_DIR}/I18nStrings.cpp
  VERBATIM)
target_sources(BookSyncHomeViewportTest PRIVATE ${HOST_I18N_DIR}/I18nKeys.h)
target_include_directories(BookSyncHomeViewportTest BEFORE PRIVATE ${HOST_I18N_DIR})
target_include_directories(BookSyncHomeViewportTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(BookSyncHomeViewportTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncHomeViewportTest)
