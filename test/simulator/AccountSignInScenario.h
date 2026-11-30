// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include "activities/Activity.h"
#include "booksync/services/AccountSignIn.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/AccountScreen.h"
#include "booksync/system/Bootstrap.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace accountSignInScenario {
using namespace booksync;
inline uint32_t timeMs = 100;
inline uint32_t clock() { return timeMs; }
// Synthetic plugin contract proof, deliberately not a production HTTP claim.
struct Plugin final : AccountSignInAdapter {
  SignInOutcome result = SignInOutcome::Pending;
  unsigned calls = 0;
  SignInCapabilities signInCapabilities() const override { return {true, true}; }
  void reply(SignInReply& out, SignInPermit permit) {
    if (!permit.permitted()) return;
    ++calls;
    out.outcome = result;
    std::strcpy(out.publicLink.data(), "https://approval.example/reader/public-code");
    out.lifetimeMs = 1000;
  }
  void beginApproval(SignInReply& out, SignInPermit permit) override { reply(out, permit); }
  void checkApproval(SignInReply& out, SignInPermit permit) override { reply(out, permit); }
  void manualSignIn(const CredentialCapture& input, SignInReply& out, SignInPermit permit) override {
    if (!input.ready()) std::_Exit(91);
    reply(out, permit);
  }
  bool adopt(DeliveryTicket expected, AccountView& out) override {
    out.ticket = {expected.owner, expected.epoch + 1};
    out.signedIn = true;
    return true;
  }
  void discard() override {}
};
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_ACCOUNT_SIGN_IN");
  if (!directory) return false;
  static Plugin plugin;
  static AccountSignIn flow(plugin);
  static unsigned frame = 0, closedPaints = 0, closedCalls = 0;
  static AccountEntry entry;
  static constexpr AccountScene scenes[] = {
      AccountScene::Out,  AccountScene::In,      AccountScene::Manual, AccountScene::Busy,    AccountScene::Phone,
      AccountScene::Wait, AccountScene::Expired, AccountScene::Failed, AccountScene::TwoStep, AccountScene::Old};
  static constexpr const char* names[] = {"account-out",      "account-in",   "account-manual",  "account-busy",
                                          "account-phone",    "account-wait", "account-expired", "account-failed",
                                          "account-two-step", "account-old"};
  mappedInputManager.simulatorClearInputFrame();
  auto check = [](bool good) {
    if (!good) std::_Exit(92);
  };
  const unsigned f = frame++;
  if (f == 0) {
    bindLibraryAccountSignIn(&flow, clock);
    showHomeScene(renderer, mappedInputManager, offlineLibrary());
  }
  const unsigned index = f / 64, step = f % 64;
  if (index >= 10) {
    bindLibraryAccountSignIn(nullptr, nullptr);
    LOG_INF("C6", "C6 synthetic plugin/service/Library/Back PASS; production transport remains unavailable");
    std::_Exit(0);
  }
  if (step == 8) {
    timeMs = 100;
    AccountView account;
    account.ticket = {7, 10 + index * 2};
    account.available = account.accountSupported = account.syncSupported = account.catalogSupported = true;
    account.service = account.selectedService = 1;
    std::strcpy(account.serviceLabel.data(), "BookOrbit");
    publishAccountView(account);
    showAccountForm(renderer, mappedInputManager, offlineLibrary());
  }
  if (step == 16) {
    const auto desired = scenes[index];
    auto action = [&](AccountAction value) {
      const auto& v = flow.signInView();
      check(offlineLibrary().accountAction({v.account.ticket, v.form, value}) == CommandStatus::Accepted);
    };
    auto settle = [&] {
      check(flow.takeWork());
      std::thread worker([&] { flow.run(); });
      worker.join();
      if (flow.settle(offlineLibrary().accountView(), timeMs)) publishAccountView(flow.signInView().account);
    };
    plugin.result = SignInOutcome::Pending;
    if (desired != AccountScene::Out) {
      action(AccountAction::Phone);
      if (desired != AccountScene::Busy) {
        if (desired == AccountScene::Failed) plugin.result = SignInOutcome::Failed;
        if (desired == AccountScene::TwoStep) plugin.result = SignInOutcome::TwoStep;
        if (desired == AccountScene::Old) plugin.result = SignInOutcome::TooOld;
        settle();
        if (desired == AccountScene::Wait) {
          action(AccountAction::Check);
          settle();
        }
        if (desired == AccountScene::Expired) {
          timeMs = 1100;
          flow.observe(offlineLibrary().accountView(), timeMs);
        }
        if (desired == AccountScene::Manual || desired == AccountScene::In) {
          action(AccountAction::Manual);
          if (desired == AccountScene::In) {
            std::strcpy(entry.server.data(), "https://library.example");
            std::strcpy(entry.user.data(), "synthetic-reader");
            std::strcpy(entry.password.data(), "synthetic-password");
            const auto& v = flow.signInView();
            check(offlineLibrary().submitAccount({v.account.ticket, v.form, AccountAction::Manual}, entry) ==
                  CommandStatus::Accepted);
            check(entry.password[0] == 0);
            plugin.result = SignInOutcome::Ready;
            settle();
          }
        }
      }
    }
    check(flow.signInView().scene == desired);
  }
  if (step == 24) {
    check(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered);
    RenderLock lock;
    std::filesystem::create_directories(directory);
    const auto path = std::filesystem::path(directory) / (std::string(names[index]) + ".pgm");
    FILE* out = std::fopen(path.c_str(), "wb");
    check(out != nullptr);
    std::fprintf(out, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, out);
    std::fclose(out);
  }
  if (step == 32) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      const auto back = BookSyncPresentation::frame(renderer, true, false).back();
      const int x = back.x + back.width / 2, y = back.y + back.height / 2;
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
  }
  if (step == 40) {
    check(flow.signInView().form == 0);
    check(!flow.busy());
    closedPaints = accountFormPaints();
    closedCalls = plugin.calls;
  }
  if (step == 56) {
    check(accountFormPaints() == closedPaints);
    check(plugin.calls == closedCalls);
  }
  return true;
}
}  // namespace accountSignInScenario
