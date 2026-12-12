// SPDX-License-Identifier: GPL-3.0-or-later
// Heap-floor policy adapted from BookSync's HeapFloor; internal fragmentation is
// checked separately from total free memory. PSRAM is data storage, never stack.
#include "Memory.h"

#include <Logging.h>

#include <cstdlib>
#include <cstring>
#if defined(ARDUINO_ARCH_ESP32) && defined(FREEINK_NET_WOLFSSL) && !defined(SIMULATOR)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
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
// A global std::mutex creates its FreeRTOS semaphore on the heap at its first
// lock (ESP-IDF pthread_mutex_init_if_static). On C3 that first lock is
// reserveSyncTls(), after the framebuffer is lent, so the ~100-byte lock pair
// outlived Wi-Fi OFF inside the lent extent and split the returning
// framebuffer's block. Static storage keeps the arena lock off the heap.
class ArenaMutex {
 public:
  ArenaMutex() : handle(xSemaphoreCreateMutexStatic(&storage)) {}
  ArenaMutex(const ArenaMutex&) = delete;
  ArenaMutex& operator=(const ArenaMutex&) = delete;
  void lock() { xSemaphoreTake(handle, portMAX_DELAY); }
  void unlock() { xSemaphoreGive(handle); }

 private:
  StaticSemaphore_t storage{};
  SemaphoreHandle_t handle;
};
ArenaMutex arenaMutex;
memory::FixedArena tlsArena;
DataBuffer tlsBacking;
TaskHandle_t tlsOwner = nullptr;
bool earlyTls = false;
void* tlsAllocate(size_t bytes) {
  if (!bytes) return nullptr;
  {
    std::lock_guard<ArenaMutex> lock(arenaMutex);
    if (tlsOwner && tlsOwner == xTaskGetCurrentTaskHandle()) {
      if (void* result = tlsArena.allocate(bytes)) return result;
#if !FREEINK_FB_PSRAM
      LOG_ERR("ADMISSION", "Reserved sync TLS arena exhausted");
      return nullptr;  // C3 strict: never fall back to the fragmented live heap.
#endif
    }
  }
#if FREEINK_FB_PSRAM
  // S3's 64 KiB arena is a guaranteed floor, not a ceiling: a larger TLS
  // allocation (big certificate chain, session growth) spills to PSRAM instead
  // of failing the refresh as Memory while PSRAM is free (0.11 #322). The
  // spill never touches internal RAM; tlsFree releases it by ownership.
  bool spill = false;
  {
    std::lock_guard<ArenaMutex> lock(arenaMutex);
    spill = tlsOwner && tlsOwner == xTaskGetCurrentTaskHandle();
  }
  if (spill) {
    void* result = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (result)
      LOG_ERR("ADMISSION", "Sync TLS arena full; spilled %u bytes to PSRAM", static_cast<unsigned>(bytes));
    else
      LOG_ERR("ADMISSION", "Sync TLS arena full; PSRAM spill of %u bytes failed", static_cast<unsigned>(bytes));
    return result;
  }
#endif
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
    std::lock_guard<ArenaMutex> lock(arenaMutex);
    if (tlsArena.owns(pointer)) {
      tlsArena.release(pointer);
      return;  // Pointer ownership permits deferred cleanup from another task.
    }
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
      std::lock_guard<ArenaMutex> lock(arenaMutex);
      oldSize = tlsArena.owns(pointer) ? tlsArena.size(pointer) : heap_caps_get_allocated_size(pointer);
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
  std::lock_guard<ArenaMutex> lock(arenaMutex);
  if (tlsBacking && earlyTls && !tlsArena.inUse()) {
    earlyTls = false;
    tlsOwner = xTaskGetCurrentTaskHandle();
    return true;
  }
  if (tlsBacking && !tlsOwner && !tlsArena.inUse()) {
    tlsArena.reset(nullptr, 0);
    tlsBacking.reset();  // Deferred cleanup finished since the last release.
  }
  if (tlsBacking) {
    LOG_ERR("ADMISSION", "Sync TLS reserve still owned");
    return false;
  }
  // One run-scoped arena, too large for the worker stack. C3 can use the
  // framebuffer RAM already parked by F11; S3 never consumes internal RAM.
  constexpr size_t bytes = FREEINK_FB_PSRAM ? 64 * 1024 : 32 * 1024;
  constexpr unsigned caps = (FREEINK_FB_PSRAM ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL) | MALLOC_CAP_8BIT;
  tlsBacking.reset(static_cast<uint8_t*>(heap_caps_malloc(bytes, caps)));
  if (!tlsBacking) {
    LOG_ERR("ADMISSION", "Cannot reserve sync TLS arena before networking");
    return false;
  }
  tlsArena.reset(tlsBacking.get(), bytes);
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
  std::lock_guard<ArenaMutex> lock(arenaMutex);
  tlsOwner = nullptr;
  earlyTls = true;
#endif
  return true;
#endif
}
bool releaseSyncTls() {
#if BOOKSYNC_TLS_ALLOCATOR
  std::lock_guard<ArenaMutex> lock(arenaMutex);
  tlsOwner = nullptr;
  earlyTls = false;
  if (tlsArena.inUse()) {
    LOG_ERR("ADMISSION", "Sync TLS cleanup pending; reserve retained");
    return false;
  }
  tlsArena.reset(nullptr, 0);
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
