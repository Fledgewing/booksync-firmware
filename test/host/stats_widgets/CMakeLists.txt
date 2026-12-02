add_executable(StatsWidgetsTest StatsWidgetsTest.cpp ApprovedSamplesTest.cpp CalendarTest.cpp TodayPagesTest.cpp WhenRecordsTest.cpp GoalForecastTest.cpp StatsWorkerTest.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Goal.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Forecast.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/StatsWorker.cpp
  ${REPO_ROOT}/src/booksync/services/ReadingStats.cpp
  ${REPO_ROOT}/src/booksync/storage/PageJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Goal.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Forecast.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/When.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Records.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/When.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Records.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Year.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Monthly.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Today.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Pages.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Week.cpp
  ${REPO_ROOT}/src/booksync/services/widgets/Streak.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Year.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Monthly.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Today.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Pages.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Week.cpp
  ${REPO_ROOT}/src/booksync/ui/widgets/Streak.cpp)
target_include_directories(StatsWidgetsTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(StatsWidgetsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(StatsWidgetsTest)
