// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

#include "MinizConfig.h"

// Bounded, caller-owned gzip cursor. The source is an already framed byte
// stream; callers must also verify its transport completion. No allocation or
// temporary output file. RFC1952 header/CRC/ISIZE and exact single-member EOF
// are checked before reporting completion. Inspired by Orbify PR315's decoder.
class GzipStream final {
 public:
  using Read = int (*)(void*, uint8_t*, size_t);
  using Allowed = bool (*)(void*);
  bool begin(Read, Allowed, void*, size_t maximumOutput);
  int read(uint8_t*, size_t);
  bool complete() const { return finished_ && !failed_ && !pending_; }

 private:
  tinfl_decompressor state_;
  uint8_t window_[32768], input_[2048];
  Read read_ = nullptr;
  Allowed allowed_ = nullptr;
  void* context_ = nullptr;
  size_t inputAt_ = 0, inputSize_ = 0, windowAt_ = 0, pendingAt_ = 0, pending_ = 0;
  uint64_t produced_ = 0;
  size_t maximum_ = 0;
  uint32_t crc_ = 0;
  bool exhausted_ = false, finished_ = false, failed_ = true;
  bool fail() {
    failed_ = true;
    return false;
  }
  bool fill();
  int byte();
  bool inflate();
  bool footer();
};
