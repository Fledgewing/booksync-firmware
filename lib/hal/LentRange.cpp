// SPDX-License-Identifier: GPL-3.0-or-later
#include "LentRange.h"

#include <cstring>

namespace LentRange {
void Scan::visit(const Block& block, const void* contents) {
  const uintptr_t blockEnd = block.address + block.bytes;
  if (blockEnd <= start || block.address >= end) return;
  if (!block.used) {
    if (block.address <= start && blockEnd >= end) wholeFree = true;
    return;
  }
  if (survivors < kListed) {
    auto& item = listed[survivors];
    item = {block.address, block.bytes, {}};
    if (contents)
      std::memcpy(item.words, contents, block.bytes < sizeof(item.words) ? block.bytes : sizeof(item.words));
  }
  ++survivors;
}
}  // namespace LentRange

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <Logging.h>
#include <esp_heap_caps.h>
#include <sdkconfig.h>

namespace LentRange {
namespace {
// multi_heap_poisoning.c:52-55 prefixes every poisoned block with
// {head_canary, alloc_size}; the walk reports the raw block.
#if CONFIG_HEAP_POISONING_LIGHT || CONFIG_HEAP_POISONING_COMPREHENSIVE
constexpr size_t kPoisonHead = 8;
#else
constexpr size_t kPoisonHead = 0;
#endif
uintptr_t lentStart = 0;
size_t lentBytes = 0;
bool reported = false;

bool walk(walker_heap_into_t heap, walker_block_info_t block, void* context) {
  auto& scan = *static_cast<Scan*>(context);
  // Only the heap that owns the extent; other heaps cannot overlap it.
  if (heap.end <= intptr_t(scan.start) || heap.start >= intptr_t(scan.end)) return false;
  // Copy the owner's leading words (after the poison head) while this heap's
  // lock is held, so the block cannot be freed underneath the copy.
  const auto* contents = static_cast<const uint8_t*>(block.ptr) + kPoisonHead;
  scan.visit({reinterpret_cast<uintptr_t>(block.ptr), block.size, block.used}, block.used ? contents : nullptr);
  return true;
}
}  // namespace

void lend(const uint8_t* start, size_t bytes) {
  lentStart = reinterpret_cast<uintptr_t>(start);
  lentBytes = start ? bytes : 0;
  reported = false;
}
bool lent() { return lentBytes != 0; }
void forget() { lend(nullptr, 0); }

bool verifyReturn() {
  if (!lentBytes) return true;
  Scan scan;
  scan.start = lentStart;
  scan.end = lentStart + lentBytes;
  heap_caps_walk_all(walk, &scan);
  const bool whole = scan.wholeFree && scan.survivors == 0;
  if (whole || reported) return whole;
  reported = true;
  LOG_ERR("HEAP", "Lent framebuffer 0x%08x+%u is split by %u live block(s)", unsigned(lentStart), unsigned(lentBytes),
          unsigned(scan.survivors));
  const size_t listed = scan.survivors < Scan::kListed ? scan.survivors : Scan::kListed;
  for (size_t i = 0; i < listed; ++i) {
    const auto& item = scan.listed[i];
    LOG_ERR("HEAP", "Survivor in lent framebuffer 0x%08x size=%u words=%08x %08x %08x %08x", unsigned(item.address),
            unsigned(item.bytes), unsigned(item.words[0]), unsigned(item.words[1]), unsigned(item.words[2]),
            unsigned(item.words[3]));
  }
  return false;
}
}  // namespace LentRange
#else
namespace LentRange {
void lend(const uint8_t*, size_t) {}
bool lent() { return false; }
void forget() {}
bool verifyReturn() { return true; }
}  // namespace LentRange
#endif
