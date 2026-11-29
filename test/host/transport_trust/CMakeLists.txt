find_package(OpenSSL REQUIRED)
add_executable(NativeTrustTest NativeTrustTest.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/NativeTrust.cpp
  ${REPO_ROOT}/src/booksync/server/bookorbit/TransportTrust.cpp)
target_include_directories(NativeTrustTest BEFORE PRIVATE ${REPO_ROOT}/lib/Memory)
target_include_directories(NativeTrustTest PRIVATE ../file_publish/stubs ${REPO_ROOT}/src)
target_link_libraries(NativeTrustTest PRIVATE GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(NativeTrustTest)
