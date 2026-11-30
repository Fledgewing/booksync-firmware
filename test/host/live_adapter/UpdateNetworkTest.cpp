#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "booksync/system/UpdateNetwork.h"
#include "booksync/system/Worker.h"
namespace booksync {
void reportMemory(const char*, size_t) {}
bool connectSavedWifi(bool (*)()) { return false; }
}  // namespace booksync
namespace {
using namespace booksync;
using namespace booksync::update;
struct Script {
  std::atomic<bool> entered{false}, block{false};
  std::atomic<unsigned> closes{0};
  FetchIo io() {
    return {this,
            [](void* p, const char*, const char*, size_t, bool) {
              auto& s = *static_cast<Script*>(p);
              s.entered.store(true);
              while (s.block.load() && UpdateNetwork::sourcePermittedForScenario()) std::this_thread::yield();
              return 200;
            },
            [](void*, char*, size_t) { return 0; },
            [](void*) { return 200; },
            [](void* p) { ++static_cast<Script*>(p)->closes; },
            [](void*) { return true; },
            [](void*) -> uint64_t { return 16 * 1024 * 1024; }};
  }
};
FetchConfig config() {
  return {{Board::Pro, {}, "firmware-x4-pro", 128 * 1024},
          update_pick::Channel::Preview,
          "https://synthetic/releases.json"};
}
void waitEntered(Script& script) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!script.entered.load() && std::chrono::steady_clock::now() < until) std::this_thread::yield();
  ASSERT_TRUE(script.entered.load());
}
class UpdateNetworkTest : public testing::Test {
  void SetUp() override {
    ASSERT_FALSE(networkAdmission().busy());
    networkAdmission().setReading(false);
    card = {};
  }
  void TearDown() override {
    EXPECT_FALSE(networkWorkerRunning());
    EXPECT_TRUE(networkAdmission().finish());
  }
};
}  // namespace
TEST_F(UpdateNetworkTest, ReadingAndForeignLeaseRefuseWithoutStealingOwnership) {
  Script script;
  UpdateNetwork source(config(), script.io());
  auto ports = source.ports();
  networkAdmission().setReading(true);
  EXPECT_FALSE(ports.check(ports.context));
  EXPECT_FALSE(networkAdmission().busy());
  networkAdmission().setReading(false);
  ASSERT_EQ(networkAdmission().begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  EXPECT_FALSE(ports.check(ports.context));
  EXPECT_TRUE(networkAdmission().busy());
  EXPECT_FALSE(script.entered.load());
}
TEST_F(UpdateNetworkTest, CancelJoinsTheActualWorkerBeforeBorrowedPortsRetire) {
  Script script;
  script.block.store(true);
  {
    UpdateNetwork source(config(), script.io());
    auto ports = source.ports();
    ASSERT_TRUE(ports.check(ports.context));
    waitEntered(script);
    EXPECT_TRUE(networkWorkerRunning());
    EXPECT_TRUE(networkAdmission().displayReady());
    EXPECT_FALSE(tailnet_display_park());
    ports.cancel(ports.context);
    EXPECT_FALSE(networkWorkerRunning());
    EXPECT_FALSE(networkAdmission().busy());
    EXPECT_GT(script.closes.load(), 0u);
  }
  EXPECT_FALSE(UpdateNetwork::sourcePermittedForScenario());
}
TEST_F(UpdateNetworkTest, CompletedSourceDrainsTokensAndCanStartAgain) {
  Script script;
  UpdateNetwork source(config(), script.io());
  auto ports = source.ports();
  for (unsigned run = 0; run < 2; ++run) {
    ASSERT_TRUE(ports.check(ports.context));
    Feed::Release out{};
    size_t done = 0, total = 0;
    Transfer result = Transfer::Pending;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (result == Transfer::Pending && std::chrono::steady_clock::now() < until) {
      result = ports.poll(ports.context, &out, done, total);
      std::this_thread::yield();
    }
    EXPECT_EQ(result, Transfer::Signature);  // Empty detached input, no invented offer.
    EXPECT_FALSE(out.tagFound);
    EXPECT_FALSE(networkWorkerRunning());
    EXPECT_FALSE(networkAdmission().busy());
  }
}
