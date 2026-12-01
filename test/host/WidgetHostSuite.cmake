# Complete widget host coverage, including dynamic C3/Full profile targets.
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
  if(directory_name MATCHES "widget" OR directory_name STREQUAL "home_viewport" OR definition MATCHES "ui/(widgets/|WidgetHost[.]cpp)")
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
foreach(required IN ITEMS BookSyncGlyphWidgetTest BookSyncTimeWidgetsTest BookSyncYearAgoWidgetTest BookSyncNextStopTest)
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
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/test-widget-host.py"
  COMMAND "${Python3_EXECUTABLE}" "${REPO_ROOT}/tools/test/widget-host.py"
          --manifest "${CMAKE_BINARY_DIR}/widget-host-targets.json"
          --out "${CMAKE_BINARY_DIR}/widget-host-results"
  DEPENDS ${booksync_widget_targets}
  USES_TERMINAL
  VERBATIM)
