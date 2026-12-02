// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "esp_heap_caps.h"
#ifdef BOOKSYNC_PACKET_FIXED
#include "TailnetPacketMemory.h"
#else
// Exact pre-fix storage domains: lwIP, MicroLink and socket RX use internal malloc.
static void* tailnet_packet_malloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_INTERNAL); }
static void* __wrap_mem_malloc(size_t n) { return tailnet_packet_malloc(n); }
#endif
extern "C" void tailnet_log_emit(const char*, ...) {}
namespace {
size_t internalFree, minimumFree, externalFree;
bool externalOk;
std::unordered_map<void*, std::pair<size_t, bool>> live;
class PacketMemory : public testing::Test {
 void SetUp() override {
   // #308 / build 967 connected envelope. No credit for the smaller 0.12 stack.
   internalFree = minimumFree = 16936;
   externalFree = 7663980;
   externalOk = true;
 }
 void TearDown() override { EXPECT_TRUE(live.empty()); }
};
}
extern "C" void* heap_caps_malloc(size_t n, unsigned caps) {
 const bool external = caps & MALLOC_CAP_SPIRAM;
 auto& available = external ? externalFree : internalFree;
 if ((external && !externalOk) || n > available) return nullptr;
 void* p = std::malloc(n);
 if (p) { available -= n; live[p] = {n, external}; minimumFree = std::min(minimumFree, internalFree); }
 return p;
}
extern "C" void heap_caps_free(void* p) {
 if (!p) return;
 const auto allocation = live.at(p);
 (allocation.second ? externalFree : internalFree) += allocation.first;
 live.erase(p); std::free(p);
}
TEST_F(PacketMemory, ConnectedRefreshPreservesDmaReserveAtMeasuredWorstTrough) {
 void* held[10]{};
 for (int n = 0; n < 4; ++n) held[n] = __wrap_mem_malloc(1536);
 held[4] = tailnet_packet_malloc(1344);
 held[5] = tailnet_packet_malloc(1344);
 held[6] = tailnet_packet_malloc(1436);
 held[7] = heap_caps_malloc(2196, MALLOC_CAP_INTERNAL);
 held[8] = heap_caps_malloc(2048, MALLOC_CAP_INTERNAL);
 held[9] = heap_caps_malloc(2048, MALLOC_CAP_INTERNAL);
 for (auto* p : held) EXPECT_NE(p, nullptr);
 EXPECT_EQ(internalFree, 10644u);
 EXPECT_GE(minimumFree, 8192u);
 // One additional transient request allocation must not erase the trough.
 void* transient = heap_caps_malloc(1024, MALLOC_CAP_INTERNAL);
 EXPECT_NE(transient, nullptr);
 EXPECT_EQ(minimumFree, 9620u);
 EXPECT_GE(minimumFree, 8192u);
 heap_caps_free(transient);
 for (auto* p : held) heap_caps_free(p);
 EXPECT_EQ(internalFree, 16936u);
 EXPECT_EQ(externalFree, 7663980u);
}
TEST_F(PacketMemory, PsramFailureCannotSpendInternalReserve) {
 externalOk = false;
 auto* packet = tailnet_packet_malloc(1344);
 EXPECT_EQ(packet, nullptr);
 EXPECT_EQ(internalFree, 16936u);
 heap_caps_free(packet);
}
#ifdef BOOKSYNC_PACKET_FIXED
TEST_F(PacketMemory, CallocZerosAndRejectsOverflow) {
 EXPECT_EQ(__wrap_mem_calloc(SIZE_MAX, 2), nullptr);
 auto* p = static_cast<unsigned char*>(__wrap_mem_calloc(8, 16));
 ASSERT_NE(p, nullptr);
 for (unsigned n = 0; n < 128; ++n) EXPECT_EQ(p[n], 0);
 heap_caps_free(p);
}
#endif
