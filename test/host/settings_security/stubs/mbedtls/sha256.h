#pragma once
#include <openssl/sha.h>
inline int mbedtls_sha256(const unsigned char* p, size_t n, unsigned char* hash, int) {
  return SHA256(p, n, hash) ? 0 : -1;
}
