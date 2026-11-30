// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

#include "Update.h"

namespace booksync::update {
// Metadata is authenticated only by the signature of the complete image that
// contains it. CRC is framing/integrity, never trust. No filename-derived board.
struct Descriptor {
  Board board = Board::C3;
  uint8_t layout[32]{};
  uint8_t dataCode[32]{};
  uint8_t returnDigest[32]{};
  char product[48]{};
};
constexpr size_t descriptorBytes = 168;
class DescriptorScan final {
 public:
  void resetDescriptor() { prefix_ = records_ = used_ = 0; }
  void feed(const uint8_t*, size_t);
  bool complete(Descriptor&) const;

 private:
  void record();
  uint8_t window_[descriptorBytes]{};
  Descriptor value_{};
  uint8_t prefix_ = 0, records_ = 0;
  uint8_t used_ = 0;
};
// Exact immutable record embedded by the build generator. Unknown metadata
// refuses installation/return. Source/flags equality is conservative evidence
// of identical durable-data behavior; differing code never implies compatibility.
static_assert(sizeof(DescriptorScan) <= 384);
bool decodeDescriptor(const uint8_t*, size_t, Descriptor&);
bool permitsReturn(const Descriptor& current, const Descriptor& previous, const uint8_t previousDigest[32]);
uint32_t descriptorCrc(const uint8_t*, size_t);
}  // namespace booksync::update
