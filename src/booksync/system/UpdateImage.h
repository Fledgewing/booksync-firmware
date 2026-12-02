// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "UpdateDescriptor.h"
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <mbedtls/sha256.h>
#else
#include <openssl/sha.h>
#endif
namespace booksync::update {
// One reader freezes bytes until inspection/writing ends. exact=0 is a flash
// slot: derive the real app length from bounded ESP segment headers, not padding.
struct ImageRead {
  void* context;
  size_t capacity, exact;
  bool (*at)(void*, size_t offset, uint8_t*, size_t length);
};
enum class ImageCheck : uint8_t { Ok, Read, Header, Size, Chip, Checksum, Hash, Metadata };
struct InspectedImage {
  Descriptor descriptor{};
  uint8_t digest[32]{};
  size_t bytes = 0;
};
class UpdateHash final {
 public:
  UpdateHash();
  ~UpdateHash();
  UpdateHash(const UpdateHash&) = delete;
  UpdateHash& operator=(const UpdateHash&) = delete;
  bool start();
  bool append(const void*, size_t);
  bool finish(uint8_t digest[32]);

 private:
#if defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_context state_{};
#else
  SHA256_CTX state_{};
#endif
};
// Worker/session workspace, reused across file/current/previous-slot passes.
// No heap, SDK I/O, paths, UI or callbacks that can replace the frozen bytes.
class ImageInspector final {
 public:
  __attribute__((used, noinline)) ImageCheck inspect(ImageRead, uint16_t runningChip, InspectedImage&);

 private:
  bool read(ImageRead, size_t, size_t, bool checksum = false);
  UpdateHash full_, body_;
  DescriptorScan metadata_;
  uint8_t bytes_[256]{};
  uint8_t xor_ = 0xef;
};
static_assert(sizeof(ImageInspector) <= 1024);
}  // namespace booksync::update
