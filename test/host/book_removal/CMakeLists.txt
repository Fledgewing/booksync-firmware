find_package(OpenSSL REQUIRED)
add_executable(BookRemovalTest BookRemovalTest.cpp
  ${REPO_ROOT}/src/booksync/services/BookRemoval.cpp
  ${REPO_ROOT}/src/booksync/services/BookFileAccess.cpp
  ${REPO_ROOT}/src/booksync/storage/SourceFile.cpp
  ${REPO_ROOT}/src/booksync/storage/Identity.cpp
  ${REPO_ROOT}/src/booksync/storage/LifecycleJournal.cpp
  ${REPO_ROOT}/src/booksync/storage/FilePublish.cpp)
target_include_directories(BookRemovalTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory)
target_link_libraries(BookRemovalTest PRIVATE GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(BookRemovalTest)
