add_executable(SavedChangesTest SavedChangesTest.cpp
  ${REPO_ROOT}/src/booksync/ui/saved_changes/Controller.cpp
  ${REPO_ROOT}/src/booksync/services/SavedChanges.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(SavedChangesTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(SavedChangesTest PRIVATE GTest::gtest_main)
gtest_discover_tests(SavedChangesTest)

add_executable(SettingsGenerationTest SettingsGenerationTest.cpp
  ${REPO_ROOT}/src/booksync/storage/SettingsGeneration.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(SettingsGenerationTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(SettingsGenerationTest PRIVATE GTest::gtest_main)
gtest_discover_tests(SettingsGenerationTest)
