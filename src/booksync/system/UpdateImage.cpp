// SPDX-License-Identifier: GPL-3.0-or-later
// ESP framing/checksum rules reused from src/network/FirmwareFlasher.cpp.
#include "UpdateImage.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>
#include <limits>
namespace booksync::update {
UpdateHash::UpdateHash() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_init(&state_);
#endif
}
UpdateHash::~UpdateHash() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_free(&state_);
#endif
}
bool UpdateHash::start() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  return mbedtls_sha256_starts(&state_, 0) == 0;
#else
  return SHA256_Init(&state_) == 1;
#endif
}
bool UpdateHash::append(const void* bytes, size_t length) {
#if defined(ARDUINO) && !defined(SIMULATOR)
  return mbedtls_sha256_update(&state_, static_cast<const uint8_t*>(bytes), length) == 0;
#else
  return SHA256_Update(&state_, bytes, length) == 1;
#endif
}
bool UpdateHash::finish(uint8_t digest[32]) {
#if defined(ARDUINO) && !defined(SIMULATOR)
  return mbedtls_sha256_finish(&state_, digest) == 0;
#else
  return SHA256_Final(digest, &state_) == 1;
#endif
}
bool ImageInspector::read(ImageRead input, size_t offset, size_t length, bool checksum) {
  while (length) {
    const auto chunk = std::min(length, sizeof(bytes_));
    if (offset > input.capacity || chunk > input.capacity - offset || !input.at(input.context, offset, bytes_, chunk) ||
        !full_.append(bytes_, chunk) || !body_.append(bytes_, chunk))
      return false;
    metadata_.feed(bytes_, chunk);
    if (checksum)
      for (size_t n = 0; n < chunk; ++n) xor_ ^= bytes_[n];
    offset += chunk;
    length -= chunk;
  }
  return true;
}
ImageCheck ImageInspector::inspect(ImageRead input, uint16_t chip, InspectedImage& out) {
  out.bytes = 0;
  out.descriptor = {};
  memset(out.digest, 0, sizeof(out.digest));
  metadata_.resetDescriptor();
  xor_ = 0xef;
  if (!input.at || input.capacity < 24 || (input.exact && input.exact > input.capacity)) return ImageCheck::Size;
  if (!full_.start() || !body_.start()) {
    LOG_ERR("UPDATE", "Image hash unavailable");
    return ImageCheck::Hash;
  }
  if (!read(input, 0, 24)) return ImageCheck::Read;
  const uint8_t segments = bytes_[1], appended = bytes_[23];
  if (bytes_[0] != 0xe9 || !segments || segments > 16 || appended > 1) return ImageCheck::Header;
  if ((uint16_t(bytes_[12]) | (uint16_t(bytes_[13]) << 8)) != chip) return ImageCheck::Chip;
  size_t offset = 24;
  for (unsigned n = 0; n < segments; ++n) {
    if (!read(input, offset, 8)) return ImageCheck::Read;
    const uint32_t count =
        uint32_t(bytes_[4]) | (uint32_t(bytes_[5]) << 8) | (uint32_t(bytes_[6]) << 16) | (uint32_t(bytes_[7]) << 24);
    offset += 8;
    if (offset > input.capacity || count > input.capacity - offset) return ImageCheck::Size;
    if (!read(input, offset, count, true)) return ImageCheck::Read;
    offset += count;
  }
  if (offset > std::numeric_limits<size_t>::max() - 16) return ImageCheck::Size;
  const size_t bodyEnd = (offset + 16) & ~size_t(15);
  if (bodyEnd > input.capacity || (appended && input.capacity - bodyEnd < 32)) return ImageCheck::Size;
  const size_t length = bodyEnd + (appended ? 32 : 0);
  if (length < 64 * 1024 || (input.exact && length != input.exact)) return ImageCheck::Size;
  if (!read(input, offset, bodyEnd - offset)) return ImageCheck::Read;
  if (bytes_[bodyEnd - offset - 1] != xor_) return ImageCheck::Checksum;
  uint8_t bodyHash[32];
  if (!body_.finish(bodyHash)) return ImageCheck::Hash;
  if (appended) {
    if (!input.at(input.context, bodyEnd, bytes_, 32)) return ImageCheck::Read;
    if (memcmp(bodyHash, bytes_, 32) || !full_.append(bytes_, 32)) return ImageCheck::Hash;
  }
  if (!full_.finish(out.digest)) return ImageCheck::Hash;
  out.bytes = length;
  return metadata_.complete(out.descriptor) ? ImageCheck::Ok : ImageCheck::Metadata;
}
}  // namespace booksync::update
