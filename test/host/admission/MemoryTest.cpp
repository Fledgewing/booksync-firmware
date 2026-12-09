// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "booksync/system/Memory.h"
#include "esp_heap_caps.h"
#include "freertos/task.h"
using namespace booksync;
extern "C" void* __wrap_esp_mbedtls_mem_calloc(size_t, size_t);
extern "C" void tailnet_log_emit(const char*, ...) {}
namespace {
size_t freeInternal, largestInternal;
bool psramOk, internalOk, accountAllocations;
unsigned attempts[2], frees;
std::unordered_map<void*, size_t> allocations;
void* (*tlsAllocate)(size_t) = nullptr;
void (*tlsRelease)(void*) = nullptr;
void* (*tlsResize)(void*, size_t) = nullptr;
void reset() {
  freeInternal = 128 * 1024;
  largestInternal = 64 * 1024;
  psramOk = internalOk = true;
  accountAllocations = false;
  attempts[0] = attempts[1] = frees = 0;
}
class Memory : public testing::Test {
  void SetUp() override { reset(); }
};
}  // namespace
extern "C" size_t heap_caps_get_free_size(unsigned caps) {
  return caps & MALLOC_CAP_SPIRAM ? 1024 * 1024 : freeInternal;
}
extern "C" size_t heap_caps_get_largest_free_block(unsigned) { return largestInternal; }
extern "C" void* heap_caps_malloc(size_t bytes, unsigned caps) {
  const bool external = caps & MALLOC_CAP_SPIRAM;
  ++attempts[external ? 1 : 0];
  if (!(external ? psramOk : internalOk)) return nullptr;
  void* result = std::malloc(bytes);
  if (result) {
    allocations[result] = bytes;
    if (accountAllocations && !external) {
      freeInternal -= bytes;
      largestInternal = std::min(largestInternal, freeInternal);
    }
  }
  return result;
}
extern "C" void* heap_caps_calloc(size_t n, size_t bytes, unsigned caps) { return heap_caps_malloc(n * bytes, caps); }
extern "C" void heap_caps_free(void* p) {
  if (p) ++frees;
  if (accountAllocations && p) {
    freeInternal += allocations.at(p);
    largestInternal = freeInternal;
  }
  allocations.erase(p);
  std::free(p);
}
extern "C" size_t heap_caps_get_allocated_size(void* p) { return allocations.at(p); }
int wolfSSL_SetAllocators(void* (*allocate)(size_t), void (*release)(void*), void* (*resize)(void*, size_t)) {
  tlsAllocate = allocate;
  tlsRelease = release;
  tlsResize = resize;
  return 0;
}
#if FREEINK_FB_PSRAM
TEST_F(Memory, DataPrefersPsramAndReleasesExactlyOnce) {
  {
    auto data = allocateData(4096);
    ASSERT_TRUE(data);
    EXPECT_EQ(attempts[1], 1u);
    EXPECT_EQ(attempts[0], 0u);
  }
  EXPECT_EQ(frees, 1u);
}
TEST_F(Memory, FallbackNeedsLargestInternalBlockAndFloor) {
  psramOk = false;
  largestInternal = 4096;
  EXPECT_FALSE(allocateData(1024));
  EXPECT_EQ(attempts[0], 0u);
  largestInternal = 64 * 1024;
  freeInternal = 1024;
  EXPECT_FALSE(allocateData(1024));
  EXPECT_EQ(attempts[0], 0u);
  freeInternal = 128 * 1024;
  EXPECT_TRUE(allocateData(1024));
  EXPECT_EQ(attempts[0], 1u);
}
TEST_F(Memory, BothAllocationFailuresReturnEmptyWithoutLeaks) {
  psramOk = internalOk = false;
  EXPECT_FALSE(allocateData(4096));
  EXPECT_EQ(attempts[0], 1u);
  EXPECT_EQ(attempts[1], 1u);
  EXPECT_EQ(frees, 0u);
}
TEST_F(Memory, BoundAndOverflowFailBeforeAllocator) {
  EXPECT_FALSE(allocateData(0));
  EXPECT_FALSE(allocateData(maximumDataBytes + 1));
  EXPECT_EQ(__wrap_esp_mbedtls_mem_calloc(SIZE_MAX, 2), nullptr);
  EXPECT_EQ(attempts[0] + attempts[1], 0u);
}
TEST_F(Memory, TlsPsramFailureCannotConsumeInternalReserve) {
  psramOk = false;
  largestInternal = 4096;
  EXPECT_EQ(__wrap_esp_mbedtls_mem_calloc(1, 1024), nullptr);
  EXPECT_EQ(attempts[0], 0u);
  largestInternal = 64 * 1024;
  auto* p = __wrap_esp_mbedtls_mem_calloc(1, 1024);
  EXPECT_NE(p, nullptr);
  heap_caps_free(p);
  EXPECT_EQ(frees, 1u);
}

TEST_F(Memory, SharedCryptoAllocatorPreservesLargeReaderAllocations) {
  ASSERT_TRUE(installNetworkMemory());
  ASSERT_NE(tlsAllocate, nullptr);
  void* p = tlsAllocate(maximumDataBytes + 1);
  ASSERT_NE(p, nullptr);
  EXPECT_EQ(attempts[1], 1u);
  EXPECT_EQ(attempts[0], 0u);
  tlsRelease(p);
  EXPECT_EQ(frees, 1u);
  EXPECT_TRUE(allocations.empty());
}
TEST_F(Memory, CryptoResizePreservesOldDataOnFailureAndGrowth) {
  ASSERT_TRUE(installNetworkMemory());
  auto* old = static_cast<unsigned char*>(tlsAllocate(64));
  ASSERT_NE(old, nullptr);
  std::memset(old, 0x5a, 64);
  psramOk = internalOk = false;
  EXPECT_EQ(tlsResize(old, 128), nullptr);
  EXPECT_EQ(frees, 0u);
  for (size_t i = 0; i < 64; ++i) EXPECT_EQ(old[i], 0x5a);
  psramOk = true;
  auto* grown = static_cast<unsigned char*>(tlsResize(old, 128));
  ASSERT_NE(grown, nullptr);
  for (size_t i = 0; i < 64; ++i) EXPECT_EQ(grown[i], 0x5a);
  EXPECT_EQ(frees, 1u);
  tlsRelease(grown);
  EXPECT_EQ(frees, 2u);
  EXPECT_TRUE(allocations.empty());
}

#else
TEST_F(Memory, C3StreamsWithinEightKiBWithoutPsram) {
  EXPECT_FALSE(allocateData(8 * 1024 + 1));
  EXPECT_EQ(attempts[0] + attempts[1], 0u);
  EXPECT_TRUE(allocateData(8 * 1024));
  EXPECT_EQ(attempts[0], 1u);
  EXPECT_EQ(attempts[1], 0u);
  EXPECT_EQ(frees, 1u);
}
TEST_F(Memory, C3LargestBlockAndAllocationFault) {
  largestInternal = 4096;
  EXPECT_FALSE(allocateData(1024));
  EXPECT_EQ(attempts[0], 0u);
  largestInternal = 64 * 1024;
  internalOk = false;
  EXPECT_FALSE(allocateData(1024));
  EXPECT_EQ(attempts[0], 1u);
  EXPECT_EQ(frees, 0u);
}
TEST_F(Memory, C3TlsOverflowAndReserve) {
  EXPECT_EQ(__wrap_esp_mbedtls_mem_calloc(SIZE_MAX, 2), nullptr);
  largestInternal = 4096;
  EXPECT_EQ(__wrap_esp_mbedtls_mem_calloc(1, 1024), nullptr);
  EXPECT_EQ(attempts[0] + attempts[1], 0u);
}
#endif

#if FREEINK_FB_PSRAM
TEST_F(Memory, ReservedTlsSurvivesFragmentationWithoutHeapFallback) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  ASSERT_TRUE(reserveSyncTls());
  const unsigned before = attempts[0] + attempts[1];
  freeInternal = 4044;
  largestInternal = 2292;
  psramOk = internalOk = false;
  auto* p = static_cast<unsigned char*>(tlsAllocate(2048));
  ASSERT_NE(p, nullptr);
  std::memset(p, 0x5a, 2048);
  auto* grown = static_cast<unsigned char*>(tlsResize(p, 4096));
  ASSERT_NE(grown, nullptr);
  for (unsigned i = 0; i < 2048; ++i) EXPECT_EQ(grown[i], 0x5a);
  EXPECT_EQ(tlsAllocate(128 * 1024), nullptr);  // Strict exhaustion.
  EXPECT_EQ(attempts[0] + attempts[1], before);
  EXPECT_FALSE(releaseSyncTls());  // A live pointer pins the backing storage.
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(2);
  tlsRelease(grown);  // Pointer ownership survives a different cleanup task.
  EXPECT_TRUE(releaseSyncTls());
  EXPECT_TRUE(allocations.empty());
}
TEST_F(Memory, ReservedTlsIsTaskScopedAndReserveFailureIsFallible) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  psramOk = internalOk = false;
  EXPECT_FALSE(reserveSyncTls());
  EXPECT_TRUE(releaseSyncTls());
  psramOk = internalOk = true;
  ASSERT_TRUE(reserveSyncTls());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(2);
  auto* other = tlsAllocate(128);
  ASSERT_NE(other, nullptr);
  const unsigned before = attempts[0] + attempts[1];
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  auto* reserved = tlsAllocate(128);
  ASSERT_NE(reserved, nullptr);
  EXPECT_EQ(attempts[0] + attempts[1], before);
  tlsRelease(reserved);
  EXPECT_TRUE(releaseSyncTls());
  tlsRelease(other);
  EXPECT_TRUE(allocations.empty());
}

#endif

#if !FREEINK_FB_PSRAM
TEST_F(Memory, C3UnreservedCryptoKeepsItsOriginalSmallAllocationBehavior) {
  ASSERT_TRUE(installNetworkMemory());
  freeInternal = 4044;
  largestInternal = 2292;
  auto* p = tlsAllocate(1024);
  ASSERT_NE(p, nullptr);  // Do not impose the S3 fallback floor on other tasks.
  EXPECT_EQ(attempts[0], 1u);
  EXPECT_EQ(attempts[1], 0u);
  tlsRelease(p);
  EXPECT_TRUE(allocations.empty());
}
#endif

#if FREEINK_FB_PSRAM
TEST_F(Memory, BootTlsReserveTransfersToWorkerWithoutASecondAllocation) {
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  ASSERT_TRUE(reserveSyncTlsEarly());
#if FREEINK_FB_PSRAM
  const auto before = attempts[0] + attempts[1];
  psramOk = internalOk = false;
#else
  // C3 defers the arena until its admitted worker has parked the display.
  EXPECT_TRUE(allocations.empty());
#endif
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(2);
  ASSERT_TRUE(reserveSyncTls());
#if !FREEINK_FB_PSRAM
  const auto before = attempts[0] + attempts[1];
  psramOk = internalOk = false;
#endif
  auto* p = tlsAllocate(4096);
  ASSERT_NE(p, nullptr);
  EXPECT_EQ(attempts[0] + attempts[1], before);
  tlsRelease(p);
  EXPECT_TRUE(releaseSyncTls());
  EXPECT_TRUE(allocations.empty());
}
#endif

#if !FREEINK_FB_PSRAM
TEST_F(Memory, C3TlsLeaseIsFallibleWithoutHoldingAnUnusedArena) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  internalOk = false;
  EXPECT_FALSE(reserveSyncTls());
  EXPECT_TRUE(releaseSyncTls());
  internalOk = true;
  largestInternal = 4096;
  EXPECT_FALSE(reserveSyncTls());
  largestInternal = 64 * 1024;
  ASSERT_TRUE(reserveSyncTls());
  ASSERT_EQ(allocations.size(), 1u);
  EXPECT_LT(allocations.begin()->second, 256u);
  EXPECT_TRUE(releaseSyncTls());
  EXPECT_TRUE(allocations.empty());
}
TEST_F(Memory, C3LiveBudgetDoesNotCaptureAnotherTasksCrypto) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  ASSERT_TRUE(reserveSyncTls());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(2);
  freeInternal = 4044;
  largestInternal = 2292;
  auto* other = tlsAllocate(1024);
  ASSERT_NE(other, nullptr);
  EXPECT_TRUE(releaseSyncTls());  // Another task's allocation does not pin this lease.
  tlsRelease(other);
  EXPECT_TRUE(allocations.empty());
}
TEST_F(Memory, C3TlsKeepsLiveCapAndBothHeapFloorsAndDeferredCleanup) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  ASSERT_TRUE(reserveSyncTls());
  auto* p = static_cast<unsigned char*>(tlsAllocate(2048));
  ASSERT_NE(p, nullptr);
  std::memset(p, 0x5a, 2048);
  auto* grown = static_cast<unsigned char*>(tlsResize(p, 4096));
  ASSERT_NE(grown, nullptr);
  for (unsigned i = 0; i < 2048; ++i) EXPECT_EQ(grown[i], 0x5a);
  auto before = attempts[0];
  EXPECT_EQ(tlsAllocate(32 * 1024), nullptr);
  auto* record = tlsAllocate(16 * 1024);
  ASSERT_NE(record, nullptr);
  before = attempts[0];
  EXPECT_EQ(tlsAllocate(16 * 1024), nullptr);  // Aggregate live cap, not just one oversized request.
  EXPECT_EQ(attempts[0], before);
  EXPECT_EQ(tlsResize(grown, 32 * 1024), nullptr);
  for (unsigned i = 0; i < 2048; ++i) EXPECT_EQ(grown[i], 0x5a);  // Failed growth preserves its owner.
  tlsRelease(record);
  freeInternal = syncMinimumFree + 64;
  EXPECT_EQ(tlsAllocate(128), nullptr);
  freeInternal = 128 * 1024;
  largestInternal = syncMinimumLargest;
  EXPECT_EQ(tlsAllocate(128), nullptr);
  EXPECT_EQ(attempts[0], before);
  EXPECT_FALSE(releaseSyncTls());
  EXPECT_FALSE(reserveSyncTls());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(2);
  tlsRelease(grown);
  EXPECT_TRUE(releaseSyncTls());
  EXPECT_TRUE(allocations.empty());
}
TEST_F(Memory, C3HandshakeScratchReturnsBeforeTheCatalogOwnerAndKeepsFullRecordSupport) {
  ASSERT_TRUE(installNetworkMemory());
  fakeMemoryTask = reinterpret_cast<TaskHandle_t>(1);
  accountAllocations = true;
  freeInternal = 70724;  // Measured post-Wi-Fi budget before an unused 32 KiB arena.
  largestInternal = 69620;
  ASSERT_TRUE(reserveSyncTls());
  auto* handshake = tlsAllocate(24 * 1024);
  auto* session = tlsAllocate(4096);
  ASSERT_NE(handshake, nullptr);
  ASSERT_NE(session, nullptr);
  EXPECT_GE(freeInternal, syncMinimumFree);
  tlsRelease(handshake);
  auto* fullRecord = tlsAllocate(16384);
  ASSERT_NE(fullRecord, nullptr);  // No reduction of TLS record capacity.
  tlsRelease(fullRecord);
  auto* catalog = heap_caps_malloc(22136 + 296 + 1280, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  ASSERT_NE(catalog, nullptr);
  EXPECT_GE(freeInternal, syncMinimumFree);
  EXPECT_GE(largestInternal, syncMinimumLargest);
  heap_caps_free(catalog);
  tlsRelease(session);
  EXPECT_TRUE(releaseSyncTls());
  EXPECT_EQ(freeInternal, 70724u);
  EXPECT_TRUE(allocations.empty());
}
#endif
