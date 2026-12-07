# WidgetCopy consumes the real generated translation-key enum. Host builds must
# not depend on a preceding PlatformIO build having populated lib/I18n.
set(BOOKSYNC_HOME_I18N "${CMAKE_CURRENT_BINARY_DIR}/i18n")
add_custom_command(
  OUTPUT "${BOOKSYNC_HOME_I18N}/I18nKeys.h"
  BYPRODUCTS "${BOOKSYNC_HOME_I18N}/I18nStrings.h" "${BOOKSYNC_HOME_I18N}/I18nStrings.cpp"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${BOOKSYNC_HOME_I18N}"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/scripts/gen_i18n.py"
          "${REPO_ROOT}/lib/I18n/translations" "${BOOKSYNC_HOME_I18N}"
  DEPENDS "${REPO_ROOT}/scripts/gen_i18n.py"
          "${REPO_ROOT}/lib/I18n/translations/english.yaml" "${REPO_ROOT}/lib/I18n/languages.json"
  WORKING_DIRECTORY "${REPO_ROOT}"
  VERBATIM)
add_custom_target(BookSyncHomeI18n DEPENDS "${BOOKSYNC_HOME_I18N}/I18nKeys.h")
add_executable(BookSyncHomeViewportTest HomeViewportTest.cpp WidgetCopyTest.cpp WidgetFocusTest.cpp WidgetChromeTest.cpp WidgetChromeLayoutsTest.cpp WidgetDetailsTest.cpp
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
add_dependencies(BookSyncHomeViewportTest BookSyncHomeI18n)
target_include_directories(BookSyncHomeViewportTest BEFORE PRIVATE "${BOOKSYNC_HOME_I18N}")
target_include_directories(BookSyncHomeViewportTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/lib/I18n)
target_link_libraries(BookSyncHomeViewportTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookSyncHomeViewportTest)
