// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateDescriptor.h"

#include <cstring>
namespace booksync::update {
namespace {
// The initial byte does not recur, so one-byte overlap is sufficient to scan
// a marker split across any transport/file chunk boundary.
static constexpr uint8_t magic[16] = {'B', 'K', 'S', 'Y', 'N', 'C', '-', 'O', 'T', 'A', '-', 'V', '1', ':', 0xa5, 0x5a};
bool nonzero(const uint8_t* bytes) {
  uint8_t value = 0;
  for (size_t i = 0; i < 32; ++i) value |= bytes[i];
  return value != 0;
}
}  // namespace
uint32_t descriptorCrc(const uint8_t* bytes, size_t length) {
  uint32_t crc = UINT32_MAX;
  for (size_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (unsigned n = 0; n < 8; ++n) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
bool decodeDescriptor(const uint8_t* bytes, size_t length, Descriptor& out) {
  if (!bytes || length != descriptorBytes || memcmp(bytes, magic, sizeof(magic)) || bytes[16] != 1 || bytes[17] < 1 ||
      bytes[17] > 3 || bytes[18] || bytes[19] || !nonzero(bytes + 20))
    return false;
  const uint32_t expected =
      uint32_t(bytes[164]) | (uint32_t(bytes[165]) << 8) | (uint32_t(bytes[166]) << 16) | (uint32_t(bytes[167]) << 24);
  if (descriptorCrc(bytes, 164) != expected) return false;
  if (!memchr(bytes + 116, 0, 48) || !version::validProduct(reinterpret_cast<const char*>(bytes + 116))) return false;
  out.board = bytes[17] == 1 ? Board::Pro : bytes[17] == 2 ? Board::Classic : Board::C3;
  memcpy(out.layout, bytes + 20, 32);
  memcpy(out.dataCode, bytes + 52, 32);
  memcpy(out.returnDigest, bytes + 84, 32);
  memcpy(out.product, bytes + 116, 48);
  return true;
}
void DescriptorScan::record() {
  Descriptor candidate;
  if (decodeDescriptor(window_, sizeof(window_), candidate)) {
    if (records_ < 2) ++records_;
    value_ = candidate;
  }
}
void DescriptorScan::feed(const uint8_t* bytes, size_t length) {
  if (!bytes && length) {
    records_ = 2;
    return;
  }
  for (size_t i = 0; i < length; ++i) {
    const uint8_t byte = bytes[i];
    if (used_) {
      window_[used_++] = byte;
      if (used_ == descriptorBytes) {
        record();
        used_ = prefix_ = 0;
      }
      continue;
    }
    if (byte == magic[prefix_]) {
      if (++prefix_ == sizeof(magic)) {
        memcpy(window_, magic, sizeof(magic));
        used_ = sizeof(magic);
        prefix_ = 0;
      }
    } else
      prefix_ = byte == magic[0] ? 1 : 0;
  }
}
bool DescriptorScan::complete(Descriptor& out) const {
  if (records_ != 1) return false;
  out = value_;
  return true;
}
bool permitsReturn(const Descriptor& current, const Descriptor& previous, const uint8_t previousDigest[32]) {
  return previousDigest && nonzero(previousDigest) && nonzero(current.returnDigest) && nonzero(current.dataCode) &&
         current.board == previous.board && !memcmp(current.layout, previous.layout, 32) &&
         !memcmp(current.dataCode, previous.dataCode, 32) && !memcmp(current.returnDigest, previousDigest, 32);
}
}  // namespace booksync::update
