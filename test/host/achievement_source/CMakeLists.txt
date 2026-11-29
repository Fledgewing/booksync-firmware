add_executable(BookSyncAchievementSourceTest AchievementSummaryTest.cpp AchievementCacheTest.cpp
 ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementSummary.cpp
 ${REPO_ROOT}/src/booksync/server/bookorbit/AchievementCache.cpp
 ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookSyncAchievementSourceTest PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory ../file_publish/stubs)
target_link_libraries(BookSyncAchievementSourceTest PRIVATE crosspoint_test_common GTest::gtest_main ArduinoJson)
gtest_discover_tests(BookSyncAchievementSourceTest)
