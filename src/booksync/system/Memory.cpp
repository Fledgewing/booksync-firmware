// SPDX-License-Identifier: GPL-3.0-or-later
// Heap-floor policy adapted from BookSync's HeapFloor; internal fragmentation is
// checked separately from total free memory. PSRAM is data storage, never stack.
#include "Memory.h"

#include <Logging.h>

#include <cstddef>
#include <cstdlib>
#include <cstring>
#if defined(ARDUINO_ARCH_ESP32) && defined(FREEINK_NET_WOLFSSL) && !defined(SIMULATOR)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <wolfssl/wolfcrypt/memory.h>
#include <wolfssl/wolfcrypt/settings.h>

#include <mutex>

#include "FixedArena.h"
#define BOOKSYNC_TLS_ALLOCATOR 1
#else
#define BOOKSYNC_TLS_ALLOCATOR 0
#endif
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_heap_caps.h>
#endif
namespace booksync {
MemorySnapshot memorySnapshot() {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  constexpr auto internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  return {heap_caps_get_free_size(internal), heap_caps_get_largest_free_block(internal),
          heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
#else
  // No simulated heap number is presented as an ESP32 measurement.
  return {SIZE_MAX, SIZE_MAX, 0};
#endif
}
void DataDeleter::operator()(uint8_t* pointer) const {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  heap_caps_free(pointer);
#else
  std::free(pointer);
#endif
}
DataBuffer allocateData(size_t bytes) {
  if (!bytes || bytes > maximumDataBytes) {
    LOG_ERR("ADMISSION", "Invalid data allocation: %u bytes", static_cast<unsigned>(bytes));
    return {};
  }
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#if FREEINK_FB_PSRAM
  // The DataBuffer deleter owns this bounded, runtime-sized allocation. It must
  // outlive parsing/decode; putting up to 64 KiB on a worker stack is unsafe.
  if (auto* p = static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)))
    return DataBuffer(p);
#endif
  const auto heap = memorySnapshot();
  constexpr size_t floor = 12 * 1024;
  constexpr size_t largestFloor = 8 * 1024;
  if (heap.internalFree < bytes + floor || heap.internalLargest < bytes + largestFloor) {
    LOG_ERR("ADMISSION", "Data deferred: internal free=%u largest=%u need=%u", static_cast<unsigned>(heap.internalFree),
            static_cast<unsigned>(heap.internalLargest), static_cast<unsigned>(bytes));
    return {};
  }
  DataBuffer result(static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
#else
  DataBuffer result(static_cast<uint8_t*>(std::malloc(bytes)));
#endif
  if (!result) LOG_ERR("ADMISSION", "Data allocation failed: %u bytes", static_cast<unsigned>(bytes));
  return result;
}
#if BOOKSYNC_TLS_ALLOCATOR
namespace {
std::mutex arenaMutex;
#if FREEINK_FB_PSRAM
memory::FixedArena tlsArena;
#else
// C3 cannot keep an unused 32 KiB backing allocation alongside its catalog
// owner. Retain the same cap on live TLS storage, returning handshake scratch
// immediately. Metadata is intrusive: no table, extra task or second buffer.
struct alignas(std::max_align_t) TlsBlock {
  TlsBlock* next;
  size_t bytes;
};
TlsBlock* tlsBlocks = nullptr;
size_t tlsBytes = 0;
constexpr size_t TlsLimit = 32 * 1024;
size_t tlsOwnedSize(void* pointer) {
  for (auto* p = tlsBlocks; p; p = p->next)
    if (p + 1 == pointer) return p->bytes - sizeof(TlsBlock);
  return 0;
}
void* allocateOwnedTls(size_t bytes) {
  constexpr size_t alignment = alignof(TlsBlock);
  if (bytes > TlsLimit - sizeof(TlsBlock)) {
    LOG_ERR("ADMISSION", "Sync TLS live budget unavailable: %u bytes", unsigned(bytes));
    return nullptr;
  }
  const size_t charged = (bytes + sizeof(TlsBlock) + alignment - 1) & ~(alignment - 1);
  const auto heap = memorySnapshot();
  // Include allocator overhead, preserving the same raw heap floors as the
  // worker admission gate. A failed allocation leaves every live block owned.
  if (charged > TlsLimit - tlsBytes || heap.internalFree < charged + syncMinimumFree + 64 ||
      heap.internalLargest < charged + syncMinimumLargest + 64) {
    LOG_ERR("ADMISSION", "Sync TLS live budget unavailable: %u bytes", unsigned(bytes));
    return nullptr;
  }
  auto* block = static_cast<TlsBlock*>(heap_caps_malloc(charged, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!block) {
    LOG_ERR("ADMISSION", "Sync TLS allocation failed: %u bytes", unsigned(bytes));
    return nullptr;
  }
  *block = {tlsBlocks, charged};
  tlsBlocks = block;
  tlsBytes += charged;
  return block + 1;  // wolfSSL transfers ownership back through tlsFree.
}
#endif
size_t syncTlsInUse() {
#if FREEINK_FB_PSRAM
  return tlsArena.inUse();
#else
  return tlsBytes;
#endif
}
DataBuffer tlsBacking;
TaskHandle_t tlsOwner = nullptr;
bool earlyTls = false;
void* tlsAllocate(size_t bytes) {
  if (!bytes) return nullptr;
  {
    std::lock_guard<std::mutex> lock(arenaMutex);
    if (tlsOwner && tlsOwner == xTaskGetCurrentTaskHandle()) {
#if FREEINK_FB_PSRAM
      void* result = tlsArena.allocate(bytes);
      if (!result) LOG_ERR("ADMISSION", "Reserved sync TLS arena exhausted");
      return result;  // Strict: never fall back to the fragmented live heap.
#else
      return allocateOwnedTls(bytes);
#endif
    }
  }
  // wolfSSL owns these runtime-sized allocations, including protected-book
  // crypto. The job buffer cap must not change reader allocation semantics.
#if !FREEINK_FB_PSRAM
  // Installing the C3 arena hook must not apply S3's fallback admission policy
  // to DERP/reader crypto on other tasks. C3's existing allocator was ordinary
  // internal allocation; the sole sync owner above remains strictly reserved.
  void* result = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!result) LOG_ERR("ADMISSION", "TLS/crypto allocation failed: %u bytes", static_cast<unsigned>(bytes));
  return result;
#else
  if (void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return p;
  const auto heap = memorySnapshot();
  constexpr size_t floor = 12 * 1024;
  constexpr size_t largestFloor = 8 * 1024;
  if (bytes > SIZE_MAX - floor || heap.internalFree < bytes + floor || heap.internalLargest < bytes + largestFloor) {
    LOG_ERR("ADMISSION", "TLS/crypto internal reserve refused %u bytes", static_cast<unsigned>(bytes));
    return nullptr;
  }
  void* result = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!result) LOG_ERR("ADMISSION", "TLS/crypto allocation failed: %u bytes", static_cast<unsigned>(bytes));
  return result;  // wolfSSL frees through tlsFree.
#endif
}
void tlsFree(void* pointer) {
  {
    std::lock_guard<std::mutex> lock(arenaMutex);
#if FREEINK_FB_PSRAM
    if (tlsArena.owns(pointer)) {
      tlsArena.release(pointer);
      return;  // Pointer ownership permits deferred cleanup from another task.
    }
#else
    for (auto** p = &tlsBlocks; *p; p = &(*p)->next) {
      auto* block = *p;
      if (block + 1 != pointer) continue;
      *p = block->next;
      tlsBytes -= block->bytes;
      heap_caps_free(block);
      return;  // Search ownership before reading any allocation prefix.
    }
#endif
  }
  DataDeleter{}(static_cast<uint8_t*>(pointer));
}
void* tlsReallocate(void* pointer, size_t bytes) {
  if (!bytes) {
    tlsFree(pointer);
    return nullptr;
  }
  DataBuffer replacement(static_cast<uint8_t*>(tlsAllocate(bytes)));
  if (!replacement) return nullptr;  // Existing TLS storage remains owned on failure.
  if (pointer) {
    size_t oldSize;
    {
      std::lock_guard<std::mutex> lock(arenaMutex);
#if FREEINK_FB_PSRAM
      oldSize = tlsArena.owns(pointer) ? tlsArena.size(pointer) : heap_caps_get_allocated_size(pointer);
#else
      oldSize = tlsOwnedSize(pointer);
      if (!oldSize) oldSize = heap_caps_get_allocated_size(pointer);
#endif
    }
    std::memcpy(replacement.get(), pointer, bytes < oldSize ? bytes : oldSize);
    tlsFree(pointer);
  }
  return replacement.release();  // wolfSSL frees through tlsFree.
}
}  // namespace
#endif
bool installNetworkMemory() {
#if BOOKSYNC_TLS_ALLOCATOR
  static bool installed = false;
  if (!installed) {
    if (wolfSSL_SetAllocators(tlsAllocate, tlsFree, tlsReallocate) != 0) {
      LOG_ERR("ADMISSION", "TLS allocator installation failed");
      return false;
    }
    installed = true;
  }
#endif
  return true;
}
bool reserveSyncTls() {
#if BOOKSYNC_TLS_ALLOCATOR
  if (!installNetworkMemory()) return false;
  std::lock_guard<std::mutex> lock(arenaMutex);
  if (tlsBacking && earlyTls && !syncTlsInUse()) {
    earlyTls = false;
    tlsOwner = xTaskGetCurrentTaskHandle();
    return true;
  }
  if (tlsBacking && !tlsOwner && !syncTlsInUse()) {
#if FREEINK_FB_PSRAM
    tlsArena.reset(nullptr, 0);
#endif
    tlsBacking.reset();  // Deferred cleanup finished since the last release.
  }
  if (tlsBacking) {
    LOG_ERR("ADMISSION", "Sync TLS reserve still owned");
    return false;
  }
  // S3 owns one PSRAM arena. C3 owns a small fallible lease and caps live
  // allocations instead: unused/returned handshake bytes remain available to
  // catalog decoding. No TLS record-size or cipher limit is reduced.
#if FREEINK_FB_PSRAM
  constexpr size_t bytes = 64 * 1024;
#else
  constexpr size_t bytes = sizeof(TlsBlock);
  const auto heap = memorySnapshot();
  if (heap.internalFree < bytes + syncMinimumFree + 64 || heap.internalLargest < bytes + syncMinimumLargest + 64) {
    LOG_ERR("ADMISSION", "Sync TLS ownership budget unavailable");
    return false;
  }
#endif
  constexpr unsigned caps = (FREEINK_FB_PSRAM ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL) | MALLOC_CAP_8BIT;
  tlsBacking.reset(static_cast<uint8_t*>(heap_caps_malloc(bytes, caps)));
  if (!tlsBacking) {
    LOG_ERR("ADMISSION", "Cannot reserve sync TLS arena before networking");
    return false;
  }
#if FREEINK_FB_PSRAM
  tlsArena.reset(tlsBacking.get(), bytes);
#endif
  tlsOwner = xTaskGetCurrentTaskHandle();
#endif
  return true;
}
bool reserveSyncTlsEarly() {
#if !FREEINK_FB_PSRAM
  // C3 still owns its framebuffer during boot. Reserving another 32 KiB here
  // violates the internal floor before F11 can park it, even for plaintext.
  // The admitted worker reserves its arena after display parking and before
  // opening any network connection, through reserveSyncTls().
  return installNetworkMemory();
#else
  if (!reserveSyncTls()) return false;
#if BOOKSYNC_TLS_ALLOCATOR
  std::lock_guard<std::mutex> lock(arenaMutex);
  tlsOwner = nullptr;
  earlyTls = true;
#endif
  return true;
#endif
}
bool releaseSyncTls() {
#if BOOKSYNC_TLS_ALLOCATOR
  std::lock_guard<std::mutex> lock(arenaMutex);
  tlsOwner = nullptr;
  earlyTls = false;
  if (syncTlsInUse()) {
    LOG_ERR("ADMISSION", "Sync TLS cleanup pending; reserve retained");
    return false;
  }
#if FREEINK_FB_PSRAM
  tlsArena.reset(nullptr, 0);
#endif
  tlsBacking.reset();
#endif
  return true;
}
void reportMemory(const char* phase, size_t stackHighWaterBytes) {
#ifdef SIMULATOR
  LOG_INF("ADMISSION", "%s: native worker completed; ESP32 heap/stack metrics unavailable", phase);
  (void)stackHighWaterBytes;
#else
  const auto heap = memorySnapshot();
  LOG_INF("ADMISSION", "%s: internal free=%u largest=%u psram free=%u stack never-used=%u bytes", phase,
          static_cast<unsigned>(heap.internalFree), static_cast<unsigned>(heap.internalLargest),
          static_cast<unsigned>(heap.psramFree), static_cast<unsigned>(stackHighWaterBytes));
#if BOOKSYNC_REFRESH_PROFILE
  LOG_INF("ADMISSION", "Heap proof: internalMin=%u integrity=%u",
          unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
          unsigned(heap_caps_check_integrity_all(false)));
#endif
#endif
}
}  // namespace booksync
