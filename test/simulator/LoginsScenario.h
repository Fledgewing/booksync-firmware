// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/system/AccountScreen.h"
#include "booksync/system/Bootstrap.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace loginsScenario {
using namespace booksync;
static constexpr const char* states[] = {"logins-summary",
                                         "sync-none",
                                         "sync-user",
                                         "sync-account",
                                         "sync-entry",
                                         "sync-derived-entry",
                                         "sync-saving",
                                         "sync-remove",
                                         "opds-none",
                                         "opds-user",
                                         "opds-account",
                                         "opds-entry",
                                         "opds-saving",
                                         "opds-remove",
                                         "login-unauthorized",
                                         "login-unavailable",
                                         "login-forbidden",
                                         "login-expired",
                                         "login-failed",
                                         "signout-none-none",
                                         "signout-none-account",
                                         "signout-none-user",
                                         "signout-account-none",
                                         "signout-account-account",
                                         "signout-account-user",
                                         "signout-user-none",
                                         "signout-user-account",
                                         "signout-user-user",
                                         "origin-result-kept",
                                         "origin-result-supplied",
                                         "origin-result-missing"};
inline void check(bool ok) {
  if (!ok) {
    LOG_ERR("F37c", "Simulator check failed");
    std::_Exit(91);
  }
}
class Fixture final : public Library {
 public:
  AccountView value{};
  LoginResult result{};
  mutable unsigned reads = 0;
  unsigned commands = 0;
  AccountFormView account{};
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  AccountView accountView() const override {
    ++reads;
    return value;
  }
  CommandStatus selectService(ServiceSelection) override { return CommandStatus::Accepted; }
  CommandStatus accountAction(AccountFormRequest r) override {
    if (r.action == AccountAction::Begin) {
      account = {};
      account.account = value;
      account.origin = value.ticket;
      account.form = 1;
      account.revision = 1;
      account.scene = AccountScene::In;
    }
    if (r.action == AccountAction::Cancel) account.form = 0;
    return CommandStatus::Accepted;
  }
  void readAccountForm(AccountFormView& out) const override {
    ++reads;
    out = account;
  }
  ClockStatus clockStatus() const override {
    ClockStatus c;
    c.evidence = ClockEvidence::LiveRtc;
    c.utcSeconds = 1;
    c.local.year = 2026;
    c.local.hour = 22;
    return c;
  }
  DeviceSnapshot deviceStatus() const override {
    DeviceSnapshot d;
    d.battery.percentKnown = true;
    d.battery.percent = 100;
    return d;
  }
  CommandStatus loginCommand(LoginRequest r, AccountEntry& e) override {
    ++commands;
    e.clear();
    if (r.action != LoginAction::Retire)
      result = {r.ticket, r.ticket, r.id, LoginError::None, true};
    else
      result = {};
    return CommandStatus::Accepted;
  }
  LoginResult loginResult() const override {
    ++reads;
    return result;
  }
  void configure(const char* state) {
    value = {};
    value.ticket = {4, 8};
    value.available = true;
    value.service = 1;
    std::memcpy(value.serviceLabel.data(), "Your service", 13);
    value.signedIn = value.accountSupported = value.syncSupported = value.catalogSupported = true;
    value.syncOrigin = LoginOrigin::User;
    value.catalogOrigin = LoginOrigin::Account;
    if (std::strstr(state, "-none")) value.syncOrigin = value.catalogOrigin = LoginOrigin::None;
    if (std::strstr(state, "-account") || std::strstr(state, "entry"))
      value.syncOrigin = value.catalogOrigin = LoginOrigin::Account;
    if (std::strstr(state, "-user")) value.syncOrigin = value.catalogOrigin = LoginOrigin::User;
    if (!std::strncmp(state, "signout-", 8)) {
      const auto* s = state + 8;
      const auto* o = std::strchr(s, '-') + 1;
      auto origin = [](const char* p) {
        return !std::strncmp(p, "account", 7) ? LoginOrigin::Account
               : !std::strncmp(p, "user", 4)  ? LoginOrigin::User
                                              : LoginOrigin::None;
      };
      value.syncOrigin = origin(s);
      value.catalogOrigin = origin(o);
    }
    if (!std::strcmp(state, "logins-summary")) {
      value.syncOrigin = LoginOrigin::User;
      value.catalogOrigin = LoginOrigin::Account;
    }
    if (!std::strcmp(state, "origin-result-kept")) {
      value.syncOrigin = value.catalogOrigin = LoginOrigin::User;
      value.syncOutcome = value.catalogOutcome = LoginOutcome::Kept;
    }
    if (!std::strcmp(state, "origin-result-supplied")) {
      value.syncOrigin = value.catalogOrigin = LoginOrigin::Account;
      value.syncOutcome = LoginOutcome::Created;
      value.catalogOutcome = LoginOutcome::Found;
    }
    if (!std::strcmp(state, "origin-result-missing")) {
      value.syncOrigin = value.catalogOrigin = LoginOrigin::None;
      value.syncOutcome = value.catalogOutcome = LoginOutcome::NotSet;
    }
  }
};
inline void capture(const char* directory, const char* name, const Fixture& f) {
  const auto reads = f.reads, commands = f.commands;
  check(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered);
  RenderLock lock;
  check(f.reads == reads && f.commands == commands);
  const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* out = std::fopen(path.c_str(), "wb");
  check(out);
  std::fprintf(out, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, out);
  std::fclose(out);
}
inline bool tick() {
  const auto* directory = std::getenv("BOOKSYNC_LOGINS_SCENARIO");
  if (!directory) return false;
  // Each specimen owns its frozen Library publication until its activity exits.
  // Resetting one shared authority before a queued replace would correctly
  // retire the old foreground and test a different transition instead.
  static Fixture fixtures[32];
  static unsigned frame = 0, closedReads = 0, closedPaints = 0;
  const auto f = frame++;
  auto& fixture = fixtures[f < 31 * 24 ? f / 24 : 31];
  mappedInputManager.simulatorClearInputFrame();
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  auto tapOrChoose = [&](uint8_t i) {
    int x = 0, y = 0;
    check(loginsControlCenter(i, x, y));
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
      return;
    }
#endif
    // Summary starts at Sign in again; fixture's navigation below uses Back
    // and directional buttons independently from specimen setup.
    key(MappedInputManager::Button::Confirm);
  };
  if (f < 31 * 24) {
    const unsigned index = f / 24, step = f % 24;
    const auto* state = states[index];
    if (step == 0) {
      fixture.configure(state);
      showLogins(renderer, mappedInputManager, fixture);
    }
    if (step == 6) {
      if (!std::strncmp(state, "origin-result-", 14)) ++fixture.value.ticket.epoch;
      loginsReviewState(state);
    }
    if (step == 12) {
      activityManager.requestUpdate();
    }
    if (step == 14) capture(directory, state, fixture);
    if (step == 16) {
      if ((!std::strncmp(state, "sync-", 5) || !std::strncmp(state, "opds-", 5)) && !std::strstr(state, "saving") &&
          !std::strstr(state, "remove")) {
        int x = 0, y = 0;
        check(loginsControlCenter(2, x, y));
        // The longest approved subtitle must retain two lines on S3. This
        // catches a native face/measure regression before fields get displaced.
        if (!gpio.deviceIsX3()) check(y >= 215 && y <= 224);
      }
      if (!std::strncmp(state, "login-", 6) && !gpio.deviceIsX3()) {
        int x = 0, y = 0;
        check(loginsControlCenter(0, x, y));
        const int expected = !std::strcmp(state, "login-unauthorized")  ? 240
                             : !std::strcmp(state, "login-unavailable") ? 234
                             : !std::strcmp(state, "login-expired")     ? 168
                                                                        : 198;
        check(y >= expected - 4 && y <= expected + 4);
      }
      // Approved initial focus: Sign in again on summary, first keyboard key
      // during entry, otherwise the first non-destructive action.
      if (!std::strcmp(state, "logins-summary"))
        check(loginsFocus() == 2);
      else if (!std::strstr(state, "entry"))
        check(loginsFocus() == 0);
    }
    if (step == 18) key(MappedInputManager::Button::Back);
    if (step == 21) {
      if (!std::strcmp(state, "logins-summary") || !std::strncmp(state, "login-", 6))
        check(loginsPage() == 255);
      else if (std::strstr(state, "remove"))
        check(loginsPage() == 1);
      else
        check(loginsPage() == 0);
    }
    return true;
  }
  const auto n = f - 31 * 24;
  // Actual product navigation: service picker -> summary -> sign-in child -> Back.
  if (n == 0) {
    fixture.configure("logins-summary");
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (n == 6) showServiceChoice(renderer, mappedInputManager, fixture);
  if (n == 10 || n == 12) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (n == 14) key(MappedInputManager::Button::Confirm);
  if (n == 22) {
    check(loginsPaints() > 0);
    tapOrChoose(2);
  }
  if (n == 30) key(MappedInputManager::Button::Back);
  if (n == 38) capture(directory, "navigation-summary-return", fixture);
  // Submit from the actual form, cancel while pending, then close summary.
  // A later durable publication must not read, repaint or reopen that view.
  if (n == 40 || n == 42) key(mappedInputManager.menuButton(MappedInputManager::Button::Up));
  if (n == 44) tapOrChoose(0);
  if (n == 46) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (n == 48) tapOrChoose(1);
  if (n == 49) check(loginsPage() == 3);
  if (n == 50 || n == 52) key(MappedInputManager::Button::Back);
  if (n == 60) {
    closedReads = fixture.reads;
    closedPaints = loginsPaints();
    ++fixture.value.ticket.epoch;
    fixture.result.pending = false;
  }
  if (n == 74) {
    check(closedReads == fixture.reads && closedPaints == loginsPaints());
    showLogins(renderer, mappedInputManager, fixture);
  }
  if (n == 80) {
    ++fixture.value.ticket.epoch;
    // A queued replacement owns the transition. The old form must not cancel
    // it by trying to pop itself after observing the changed account epoch.
    showLogins(renderer, mappedInputManager, fixture);
  }
  if (n == 86) check(loginsPage() == 0);
  bool touch = false;
#if CROSSINK_APP_CAP_TOUCH
  touch = mappedInputManager.hasTouch();
#endif
  static unsigned long heldAt = 0;
  static unsigned releasedAt = 0;
  static int compactKeyY = 0;
  if (n == 88 || n == 90) key(mappedInputManager.menuButton(MappedInputManager::Button::Up));
  if (n == 92) tapOrChoose(0);
  if (n >= 94 && n <= 97) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (n == 98) tapOrChoose(4);
  if (n == 100) {
    int x = 0;
    check(loginsControlCenter(35, x, compactKeyY));
  }
  if (!touch && n >= 102 && n <= 130) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (n == 132) {
    heldAt = millis();
#if CROSSINK_APP_CAP_TOUCH
    if (touch) {
      int x = 0, y = 0;
      check(loginsControlCenter(45, x, y));
      mappedInputManager.simulatorInjectTouchDown(x, y);
    } else
#endif
      mappedInputManager.simulatorInjectPress(MappedInputManager::Button::Confirm);
  }
  if (heldAt && !releasedAt && millis() - heldAt >= 650) {
#if CROSSINK_APP_CAP_TOUCH
    if (touch) {
      int x = 0, y = 0;
      check(loginsControlCenter(45, x, y));
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
      key(MappedInputManager::Button::Confirm);
    releasedAt = n;
  }
  if (releasedAt && n == releasedAt + 4) {
    check(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered);
    int x = 0, y = 0;
    check(loginsControlCenter(35, x, y));
    check(y > compactKeyY + 10);
    check(loginsControlInk(35));  // SDK's null Shift label must have translated ink.
  }
  if (releasedAt && (n == releasedAt + 6 || n == releasedAt + 10)) key(MappedInputManager::Button::Back);
  if (releasedAt && n == releasedAt + 14) {
    check(loginsPage() == 255);
    LOG_INF("F37c", "BookSync F37c PASS: 31 specimens, navigation, Back, closed-paint/read guard");
    std::_Exit(0);
  }
  return true;
}
}  // namespace loginsScenario
