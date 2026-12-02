# Complete #125 host coverage, including dynamic C3/Full profile targets.
# Index/native-cover, layout-editor and FilePublish tests are also touched by
# this PR and must not fall outside the widget-directory discovery.
# Discover executable targets from every widget/renderer/WidgetHost directory;
# do not select individual GoogleTest names (names may collide across binaries).
get_property(booksync_test_directories DIRECTORY PROPERTY SUBDIRECTORIES)
set(booksync_widget_targets)
foreach(directory IN LISTS booksync_test_directories)
  if(NOT directory MATCHES "/host/")
    continue()
  endif()
  file(READ "${directory}/CMakeLists.txt" definition)
  get_filename_component(directory_name "${directory}" NAME)
  if(directory_name MATCHES "widget" OR directory_name MATCHES "^(home_viewport|device_index|layout_editor|file_publish)$" OR definition MATCHES "ui/(widgets/|WidgetHost[.]cpp)")
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
      get_target_property(kind "${target}" TYPE)
      if(kind STREQUAL "EXECUTABLE")
        list(APPEND booksync_widget_targets "${target}")
      endif()
    endforeach()
  endif()
endforeach()
list(SORT booksync_widget_targets)
foreach(required IN ITEMS BookSyncGlyphWidgetTest BookSyncTimeWidgetsTest BookSyncYearAgoWidgetTest BookSyncNextStopTest
                          BookSyncIndexTest BookSyncNativeCoverTest BookSyncLayoutEditorTest FilePublishTest)
  if(NOT required IN_LIST booksync_widget_targets)
    message(FATAL_ERROR "Widget host suite is missing ${required}")
  endif()
endforeach()
set(widget_manifest "[\n")
set(separator "")
foreach(target IN LISTS booksync_widget_targets)
  string(APPEND widget_manifest "${separator}{\"target\":\"${target}\",\"executable\":\"$<TARGET_FILE:${target}>\"}")
  set(separator ",\n")
endforeach()
string(APPEND widget_manifest "\n]\n")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/widget-host-targets.json" CONTENT "${widget_manifest}")
add_custom_target(booksync-widget-host-suite
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/test-ui-boundary.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/test-server-boundary.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/test/scripts/test_booksync_widget_artwork.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/test/scripts/test_booksync_caption_symbols.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/test/scripts/test_compact_builtin_glyphs.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/test-library-contract.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/test-widget-host.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/widget-host.py"
          --manifest "${CMAKE_BINARY_DIR}/widget-host-targets.json"
          --out "${CMAKE_BINARY_DIR}/widget-host-results"
  DEPENDS ${booksync_widget_targets}
  USES_TERMINAL
  VERBATIM)
