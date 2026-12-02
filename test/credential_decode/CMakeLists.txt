add_executable(CredentialDecodeTest CredentialDecodeTest.cpp ${REPO_ROOT}/lib/Serialization/ObfuscationUtils.cpp)
target_include_directories(CredentialDecodeTest PRIVATE stubs ${REPO_ROOT}/lib/Serialization)
set_property(TARGET CredentialDecodeTest PROPERTY CXX_STANDARD 17)
add_test(NAME CredentialDecodeTest COMMAND CredentialDecodeTest)
