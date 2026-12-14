// SPDX-License-Identifier: GPL-3.0-or-later
#include "GzipStream.h"

#include <algorithm>
#include <cstring>
#if defined(ESP_PLATFORM)
#include <esp_rom_crc.h>
#endif
namespace {
uint32_t crc(uint32_t previous, const uint8_t* bytes, size_t size) {
#if defined(ESP_PLATFORM)
  return esp_rom_crc32_le(previous, bytes, size);
#else
  return mz_crc32(previous, bytes, size);
#endif
}
uint32_t little32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
}  // namespace
bool GzipStream::fill() {
  if (inputAt_ < inputSize_) return true;
  if (exhausted_ || failed_) return false;
  if (!allowed_ || !allowed_(context_)) {
    failed_ = true;
    return false;
  }
  const int count = read_(context_, input_, sizeof(input_));
  if (count < 0 || size_t(count) > sizeof(input_)) {
    failed_ = true;
    return false;
  }
  inputAt_ = 0;
  inputSize_ = size_t(count);
  exhausted_ = count == 0;
  return count > 0;
}
int GzipStream::byte() { return fill() ? input_[inputAt_++] : -1; }
bool GzipStream::begin(Read read, Allowed allowed, void* context, size_t maximumOutput) {
  read_ = read;
  allowed_ = allowed;
  context_ = context;
  maximum_ = maximumOutput;
  inputAt_ = inputSize_ = windowAt_ = pendingAt_ = pending_ = 0;
  produced_ = crc_ = 0;
  exhausted_ = finished_ = false;
  failed_ = !read || !allowed || !maximumOutput;
  if (failed_) return false;
  uint8_t header[10];
  for (auto& b : header) {
    const auto next = byte();
    if (next < 0) return fail();
    b = uint8_t(next);
  }
  if (header[0] != 31 || header[1] != 139 || header[2] != 8 || (header[3] & 0xe0)) return fail();
  uint32_t headerCrc = crc(0, header, sizeof(header));
  const auto headerByte = [&]() {
    const int value = byte();
    if (value >= 0) {
      const uint8_t b = uint8_t(value);
      headerCrc = crc(headerCrc, &b, 1);
    }
    return value;
  };
  if (header[3] & 4) {
    const int low = headerByte(), high = headerByte();
    if (low < 0 || high < 0) return fail();
    for (unsigned n = unsigned(low) | (unsigned(high) << 8); n; --n)
      if (headerByte() < 0) return fail();
  }
  for (unsigned flag : {8u, 16u}) {
    if (!(header[3] & flag)) continue;
    int value;
    do {
      value = headerByte();
      if (value < 0) return fail();
    } while (value);
  }
  if (header[3] & 2) {
    const int low = byte(), high = byte();
    if (low < 0 || high < 0 || (headerCrc & 65535) != (unsigned(low) | (unsigned(high) << 8))) return fail();
  }
  tinfl_init(&state_);
  return true;
}
bool GzipStream::footer() {
  uint8_t bytes[8];
  for (auto& b : bytes) {
    const int value = byte();
    if (value < 0) return false;
    b = uint8_t(value);
  }
  // Reject concatenated members, trailing bytes and a read/cancellation error.
  return little32(bytes) == crc_ && little32(bytes + 4) == produced_ && byte() < 0 && exhausted_ && !failed_;
}
bool GzipStream::inflate() {
  fill();
  if (failed_ || !allowed_(context_)) return false;
  size_t input = inputSize_ - inputAt_, output = sizeof(window_) - windowAt_;
  const auto status = tinfl_decompress(&state_, input_ + inputAt_, &input, window_, window_ + windowAt_, &output,
                                       exhausted_ ? 0 : TINFL_FLAG_HAS_MORE_INPUT);
  inputAt_ += input;
  if (status < TINFL_STATUS_DONE || (!input && !output && status != TINFL_STATUS_DONE)) return false;
  if (output > maximum_ - produced_) return false;
  crc_ = crc(crc_, window_ + windowAt_, output);
  produced_ += output;
  pendingAt_ = windowAt_;
  pending_ = output;
  windowAt_ = (windowAt_ + output) % sizeof(window_);
  if (status == TINFL_STATUS_DONE) {
    if (!footer()) return false;
    finished_ = true;
  }
  return true;
}
int GzipStream::read(uint8_t* out, size_t capacity) {
  const auto a = reinterpret_cast<uintptr_t>(out), b = reinterpret_cast<uintptr_t>(this);
  const bool overlaps = capacity && (a <= b ? b - a < capacity : a - b < sizeof(*this));
  if (overlaps || capacity > 0x7fffffffu) return -1;
  if (failed_ || !allowed_ || !allowed_(context_) || (!out && capacity)) {
    failed_ = true;
    return -1;
  }
  size_t count = 0;
  while (count < capacity) {
    if (!allowed_(context_)) {
      failed_ = true;
      return -1;
    }
    if (pending_) {
      const auto size = std::min(capacity - count, pending_);
      memcpy(out + count, window_ + pendingAt_, size);
      pendingAt_ += size;
      pending_ -= size;
      count += size;
    } else if (finished_) {
      break;
    } else if (!inflate()) {
      failed_ = true;
      return -1;
    }
  }
  return int(count);
}
