#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

#include "../../fixtures/update_descriptor/Flash.h"
#include "activities/RenderLock.h"
#include "booksync/interface/Library.h"
#include "booksync/services/UpdateBinding.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/UpdateRuntime.h"
#include "booksync/system/UpdateStage.h"
#include "booksync/system/Worker.h"
RenderLock::RenderLock(Mode) { isLocked = true; }
RenderLock::~RenderLock() = default;
namespace booksync {
UpdateBinding runtimeBinding;
void bindUpdates(UpdateBinding value) { runtimeBinding = value; }
bool networkDisplayReady() { return networkAdmission().displayReady(); }
bool retainedUpgradeReady() { return true; }
bool upgradeRecoveryRequired() { return false; }
}  // namespace booksync
namespace {
using namespace booksync;
using namespace booksync::update;
class RuntimeLibrary final : public Library {
 public:
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  UpdateView updateView() const override {
    return runtimeBinding.view ? runtimeBinding.view(runtimeBinding.context) : UpdateView{};
  }
  bool updateCommand(UpdateRequest request) override {
    return runtimeBinding.command && runtimeBinding.command(runtimeBinding.context, request);
  }
};
struct RuntimeFixture {
  update_test::Signer signer;
  update_test::Flash io;
  std::vector<uint8_t> source = update_test::image(io, "0.12.0-preview.1"), target;
  RuntimeLibrary library;
  std::string feed, detached, payload, empty;
  const std::string* response = nullptr;
  size_t offset = 0;
  uint64_t freeBytes = 16 * 1024 * 1024;
  FetchIo transport() {
    return {this,
            [](void* p, const char* url, const char* spool, size_t maximum, bool firmware) {
              auto& f = *static_cast<RuntimeFixture*>(p);
              f.offset = 0;
              f.response = firmware ? &f.payload : strstr(url, ".sig") ? &f.detached : &f.feed;
              if (f.response->size() > maximum) return 0;
              if (firmware) card.files[spool] = *f.response;
              return 200;
            },
            [](void* p, char* out, size_t count) {
              auto& f = *static_cast<RuntimeFixture*>(p);
              if (!f.response) return -1;
              const auto n = std::min(count, f.response->size() - f.offset);
              memcpy(out, f.response->data() + f.offset, n);
              f.offset += n;
              return static_cast<int>(n);
            },
            [](void* p) {
              auto& f = *static_cast<RuntimeFixture*>(p);
              return f.response && f.offset == f.response->size() ? 200 : 0;
            },
            [](void* p) { static_cast<RuntimeFixture*>(p)->response = nullptr; },
            [](void*) { return true; },
            [](void* p) -> uint64_t { return static_cast<RuntimeFixture*>(p)->freeBytes; }};
  }
  void serve() {
    auto selected = update_test::release(signer, target, "0.12.0-preview.2",
                                         io.board == Board::Pro       ? "firmware-x4-pro"
                                         : io.board == Board::Classic ? "firmware-x4-classic"
                                                                      : "firmware-x3-x4");
    const auto url = std::string("https://synthetic/") + selected.firmwareUrl;
    strcpy(selected.firmwareUrl, url.c_str());
    feed = update_test::releaseFeed(selected);
    detached = update_test::feedSignature(signer, feed);
    payload.assign(reinterpret_cast<const char*>(target.data()), target.size());
  }
  RuntimeFixture(Board board = Board::Pro) : io(board) {
    endUpdates();
    EXPECT_FALSE(networkAdmission().busy());
    networkAdmission().setReading(false);
    card = {};
    card.oneReader = true;
    uint8_t hash[32];
    SHA256(source.data(), source.size(), hash);
    target = update_test::image(io, "0.12.0-preview.2", hash);
    memcpy(io.images[0].data(), source.data(), source.size());
    EXPECT_TRUE(updateScenarioBoot());
    configure(false);
  }
  ~RuntimeFixture() {
    endUpdates();
    updateScenarioPorts({});
  }
  void configure(bool targetBoot) {
    NativeConfig config{update_test::metadata(targetBoot ? target : source), signer.rootHex.c_str()};
    EXPECT_TRUE(updateScenarioPorts({&io, config, transport(), targetBoot ? "0.12.0-preview.2" : "0.12.0-preview.1"}));
  }
  void stage() {
    card.files["/.booksync/update.image"] = std::string(reinterpret_cast<const char*>(target.data()), target.size());
    auto selected = update_test::release(signer, target, "0.12.0-preview.2",
                                         io.board == Board::Pro       ? "firmware-x4-pro"
                                         : io.board == Board::Classic ? "firmware-x4-classic"
                                                                      : "firmware-x3-x4");
    const auto url = std::string("https://synthetic/") + selected.firmwareUrl;
    strcpy(selected.firmwareUrl, url.c_str());
    UpdateStage staged;
    ASSERT_TRUE(staged.saveRelease(selected));
  }
  bool command(UpdateAction action) {
    auto value = library.updateView();
    return library.updateCommand({action, value.revision});
  }
  void paint() { acknowledgeUpdateFrame(library.updateView().revision); }
  void install() {
    ASSERT_EQ(library.updateView().screen, UpdateScreen::Confirm);
    paint();
    ASSERT_TRUE(command(UpdateAction::Confirm));
    workUpdates(true);
    ASSERT_EQ(library.updateView().screen, UpdateScreen::Install);
    paint();
    workUpdates(true);
  }
};
}  // namespace
TEST(UpdateRuntime, FreshRealFrameRequiredForEachDestructiveStepAndRestartOccursOnce) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  const auto first = f.library.updateView();
  ASSERT_EQ(first.screen, UpdateScreen::Confirm);
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  acknowledgeUpdateFrame(first.revision + 1);
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  workUpdates(true);
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Install);
  workUpdates(true);
  EXPECT_EQ(f.io.erases, 0u);
  f.paint();
  workUpdates(true);
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Restart);
  EXPECT_EQ(f.io.selects, 1u);
  EXPECT_EQ(f.io.restarts, 0u);
  workUpdates(true);
  EXPECT_EQ(f.io.restarts, 0u);
  f.paint();
  workUpdates(true);
  workUpdates(true);
  EXPECT_EQ(f.io.restarts, 1u);
  EXPECT_LE(card.maxReaders, 1);
  EXPECT_EQ(card.handles, 0);
}
TEST(UpdateRuntime, RetiredOwnerAndFramesCannotAuthorizeANewVisit) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  auto old = f.library.updateView();
  f.paint();
  endUpdates();
  ASSERT_TRUE(beginUpdates());
  EXPECT_NE(old.revision, f.library.updateView().revision);
  acknowledgeUpdateFrame(old.revision);
  EXPECT_FALSE(f.library.updateCommand({UpdateAction::Confirm, old.revision}));
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  f.paint();
  EXPECT_TRUE(f.command(UpdateAction::Confirm));
  EXPECT_EQ(f.io.erases, 0u);
}
TEST(UpdateRuntime, FailedWriteRemainsUnknownUntilAnActualSimulatedNextBoot) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  f.io.writeOk = false;
  f.install();
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Unavailable);
  EXPECT_TRUE(updateAwaitingBoot());
  EXPECT_EQ(f.io.selects, 0u);
  endUpdates();
  ASSERT_TRUE(beginUpdates());
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Unavailable);
  f.paint();
  EXPECT_FALSE(f.command(UpdateAction::Check));
  endUpdates();
  ASSERT_TRUE(updateScenarioBoot());
  ASSERT_TRUE(beginUpdates());
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Interrupted);
  f.paint();
  EXPECT_TRUE(f.command(UpdateAction::Check));
}
TEST(UpdateRuntime, VerifiedNextBootAndReturnKeepTheApprovedReturnProgressUntilRestart) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  f.install();
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Restart);
  f.paint();
  workUpdates(true);
  ASSERT_EQ(f.io.restarts, 1u);
  endUpdates();
  f.io.bootSelected();
  f.configure(true);
  ASSERT_TRUE(updateScenarioBoot());
  ASSERT_TRUE(beginUpdates());
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Success);
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Return));
  workUpdates(true);
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Rollback);
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::ConfirmReturn));
  workUpdates(true);
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::RollbackProgress);
  const auto writes = f.io.writes;
  f.paint();
  workUpdates(true);
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::RollbackProgress);
  EXPECT_EQ(f.io.writes, writes);
  EXPECT_EQ(f.io.selects, 2u);
  workUpdates(true);
  EXPECT_EQ(f.io.restarts, 1u);
  f.paint();
  workUpdates(true);
  workUpdates(true);
  EXPECT_EQ(f.io.restarts, 2u);
}

TEST(UpdateRuntime, HiddenOwnerCannotAcceptCommandsOrReuseItsPriorFrame) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  f.paint();
  workUpdates(false);
  f.paint();
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  workUpdates(true);
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  f.paint();
  EXPECT_TRUE(f.command(UpdateAction::Confirm));
  EXPECT_EQ(f.io.erases, 0u);
}

TEST(UpdateRuntime, FreshAuthenticatedSourceReachesPreflightThroughTheRealWorkerAndPolicy) {
  RuntimeFixture f;
  f.serve();
  ASSERT_TRUE(beginUpdates());
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Check));
  workUpdates(true);  // explicit rendered menu command, no forced public view.
  const auto wait = [&](UpdateScreen wanted) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (f.library.updateView().screen != wanted && std::chrono::steady_clock::now() < until) {
      f.paint();
      workUpdates(true);
      std::this_thread::yield();
    }
    EXPECT_EQ(f.library.updateView().screen, wanted);
  };
  wait(UpdateScreen::Ready);
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Download));
  workUpdates(true);
  wait(UpdateScreen::Confirm);
  EXPECT_EQ(f.io.erases, 0u);
  EXPECT_EQ(f.io.selects, 0u);
  EXPECT_LE(card.maxReaders, 1);
}

TEST(UpdateRuntime, StorageChildRevalidatesThePinnedOfferAndFreshCardCapacity) {
  RuntimeFixture f;
  f.serve();
  ASSERT_TRUE(beginUpdates());
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Check));
  const auto wait = [&](UpdateScreen wanted) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (f.library.updateView().screen != wanted && std::chrono::steady_clock::now() < until) {
      f.paint();
      workUpdates(true);
      std::this_thread::yield();
    }
    EXPECT_EQ(f.library.updateView().screen, wanted);
  };
  wait(UpdateScreen::Ready);
  f.freeBytes = 0;
  f.paint();
  ASSERT_TRUE(f.command(UpdateAction::Download));
  wait(UpdateScreen::Space);
  prepareUpdateChild();
  endUpdates();
  ASSERT_TRUE(beginUpdates());
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Space);
  prepareUpdateChild();
  endUpdates();
  f.freeBytes = 16 * 1024 * 1024;
  ASSERT_TRUE(beginUpdates());
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Ready);
  EXPECT_EQ(f.io.erases, 0u);
  EXPECT_FALSE(networkAdmission().busy());
}
TEST(UpdateRuntime, NewsChildReconcilesTheActualRunningVersionAgain) {
  RuntimeFixture f;
  f.stage();
  ASSERT_TRUE(beginUpdates());
  f.install();
  f.paint();
  workUpdates(true);
  endUpdates();
  f.io.bootSelected();
  f.configure(true);
  ASSERT_TRUE(updateScenarioBoot());
  ASSERT_TRUE(beginUpdates());
  ASSERT_EQ(f.library.updateView().screen, UpdateScreen::Success);
  const auto writes = f.io.writes;
  prepareUpdateChild();
  endUpdates();
  ASSERT_TRUE(beginUpdates());
  EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Success);
  EXPECT_EQ(f.io.writes, writes);
  EXPECT_EQ(f.io.restarts, 1u);
}

TEST(UpdateRuntime, EachBoardReachesReadyFromTheAdmittedSignedFeed) {
  for (auto board : {Board::Pro, Board::Classic, Board::C3}) {
    RuntimeFixture f(board);
    f.serve();
    ASSERT_TRUE(beginUpdates());
    f.paint();
    ASSERT_TRUE(f.command(UpdateAction::Check));
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (f.library.updateView().screen != UpdateScreen::Ready && std::chrono::steady_clock::now() < until) {
      f.paint();
      workUpdates(true);
      std::this_thread::yield();
    }
    EXPECT_EQ(f.library.updateView().screen, UpdateScreen::Ready) << unsigned(board);
  }
}
