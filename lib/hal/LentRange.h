// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

// The C3 network phase frees the framebuffer so the radio session can use its
// extent. Anything still allocated inside that extent when the frame comes
// back outlived the session and splits the block Home's owners need. The check
// below names those objects; each one is a defect to fix at its owner (create
// it before the lend, free it at Wi-Fi OFF, or reuse it across sessions).
namespace LentRange {
struct Block {
  uintptr_t address;
  size_t bytes;
  bool used;
};
struct Survivor {
  uintptr_t address;
  size_t bytes;
  uint32_t words[4];
};
// Pure scan over one heap walk: is [start, start + bytes) inside one free
// block, and which used blocks overlap it.
struct Scan {
  static constexpr size_t kListed = 16;
  uintptr_t start = 0;
  uintptr_t end = 0;
  bool wholeFree = false;
  size_t survivors = 0;
  Survivor listed[kListed] = {};
  void visit(const Block& block, const void* contents);
};

// Remember the extent being freed; forget() once the frame is back.
void lend(const uint8_t* start, size_t bytes);
bool lent();
void forget();
// Walk every heap under each heap's lock. Logs [ERR] once per lease with each
// survivor. Returns true when the whole extent is one free block (or nothing
// is lent).
bool verifyReturn();
}  // namespace LentRange
