// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include "booksync/system/Admission.h"
#include "lib/hal/HalSyncNetwork.h"
using namespace booksync;
namespace {
Admission* owner;
bool canceled;
MemorySnapshot heap;
bool permit() { return !canceled && owner->permitted(); }
void startTailnet() {
  // GOT_IP starts the transport; its allocations cannot revoke the phase.
  heap = {16936, 7156, 1024 * 1024};
}
struct NetworkSequence : testing::Test {
  Admission admission{{nullptr, [](void*) { return heap; }, [](void*) { return true; },
                       [](void*) { return true; }, [](void*) { station = false; return true; }}, false};
  void SetUp() override {
    owner = &admission;
    canceled = station = false;
    clockMs = 0;
    connectedAt = 12000;
    gotIp = startTailnet;
    heap = {128 * 1024, 64 * 1024, 1024 * 1024};
    admission.setReading(false);
    ASSERT_EQ(admission.begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  }
  void TearDown() override { EXPECT_TRUE(admission.finish()); }
};
}
TEST_F(NetworkSequence, SavedJoinHasManualAssociationBudgetAndSurvivesGotIpPressure) {
  EXPECT_TRUE(HalSyncNetwork::join("fixture", "", permit));
  EXPECT_EQ(clockMs, 12000u);
  EXPECT_TRUE(permit());
  EXPECT_TRUE(station);
  EXPECT_EQ(heap.internalFree, 16936u);
}
TEST_F(NetworkSequence, TailnetHandshakeOutlastsFormerIdleWindowWithWorkerLease) {
  connectedAt = 50;
  auto worker = admission.acquire(Resource::Worker);
  auto tls = admission.acquire(Resource::Tls);
  ASSERT_TRUE(worker && tls);
  ASSERT_TRUE(HalSyncNetwork::join("fixture", "", permit));
  for (unsigned tick = 0; tick < 240; ++tick) {
    delay(50); // Twelve seconds waiting for transport, beyond the old 4.4 s idle cutoff.
    EXPECT_TRUE(permit());
    EXPECT_FALSE(tailnet_service_idle());
    EXPECT_FALSE(admission.storageIdle());
    EXPECT_TRUE(station);
  }
  worker.reset();
  tls.reset();
  EXPECT_TRUE(admission.finish());
  EXPECT_FALSE(station);
  EXPECT_TRUE(tailnet_service_idle());
}
TEST_F(NetworkSequence, ExplicitCancellationStopsJoinAndDrainsOwner) {
  canceled = true;
  EXPECT_FALSE(HalSyncNetwork::join("fixture", "", permit));
  EXPECT_FALSE(station);
  EXPECT_TRUE(admission.finish());
  EXPECT_TRUE(tailnet_service_idle());
}
TEST_F(NetworkSequence, AssociationTimeoutIsBounded) {
  connectedAt = 20000;
  EXPECT_FALSE(HalSyncNetwork::join("fixture", "", permit));
  EXPECT_EQ(clockMs, 15000u);
}

TEST(NetworkControl, PreparationDoesNotJoinOrEnableTheRadioAndPropagatesFailure) {
  station = false;
  networkControlStarts = 0;
  networkControlReady = true;
  EXPECT_TRUE(HalSyncNetwork::prepareControl());
  EXPECT_EQ(networkControlStarts, 1u);
  EXPECT_FALSE(station);
  networkControlReady = false;
  EXPECT_FALSE(HalSyncNetwork::prepareControl());
  EXPECT_EQ(networkControlStarts, 2u);
  EXPECT_FALSE(station);
  networkControlReady = true;
}
