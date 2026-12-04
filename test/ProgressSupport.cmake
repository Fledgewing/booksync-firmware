# Shared production projection dependencies. Static archive members are selected
# only when a target's real ReadModel, Queries or native Capture requires them.
add_library(BookSyncProgressSupport STATIC
  ${REPO_ROOT}/src/booksync/server/bookorbit/AuthRejection.cpp
  ${REPO_ROOT}/src/booksync/services/IncomingFinish.cpp
  ${REPO_ROOT}/src/booksync/services/ProgressView.cpp
  ${REPO_ROOT}/src/booksync/services/PositionPolicy.cpp
  ${REPO_ROOT}/src/booksync/storage/LocalReading.cpp
  ${REPO_ROOT}/src/booksync/storage/SourcePaths.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/storage/PositionStore.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp)
target_include_directories(BookSyncProgressSupport PRIVATE ${REPO_ROOT}/test/host/file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(BookSyncProgressSupport PUBLIC OpenSSL::Crypto)
endif()
function(booksync_progress_dependencies directory)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(target IN LISTS targets)
    get_target_property(sources ${target} SOURCES)
    foreach(source IN LISTS sources)
      if(source MATCHES "/src/booksync/(services/(ReadModel|Queries)|reader/Capture|server/bookorbit/(NativeProgress|NativeState|LiveAdapter|MatchBindings))\\.cpp$")
        target_link_libraries(${target} PRIVATE BookSyncProgressSupport)
        break()
      endif()
    endforeach()
  endforeach()
  get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(child IN LISTS children)
    booksync_progress_dependencies("${child}")
  endforeach()
endfunction()
booksync_progress_dependencies("${CMAKE_CURRENT_SOURCE_DIR}")
