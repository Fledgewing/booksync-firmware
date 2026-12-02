// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>
#include <KOReaderCredentialStore.h>
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/interface/Library.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/AccountScreen.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/LibraryAccount.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/Worker.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace accountPasswordScenario {
using namespace booksync;
inline bool tick() {
  const char* mode = std::getenv("BOOKSYNC_ACCOUNT_PASSWORD");
  if (!mode) return false;
  static unsigned frame = 0, stage = 0, settled = 0, closed = 0;
  static bool captured = false, baselineClosed = false, retried = false;
  static AccountFormView view;
  static AccountEntry entry;
  const unsigned f = frame++;
  auto check = [&](bool good) {
    if (!good) {
      LOG_ERR("C6", "Manual live check failed at stage=%u frame=%u", stage, f);
      std::fflush(nullptr);
      std::_Exit(94);
    }
  };
  auto& library = homeLibrary();
  mappedInputManager.simulatorClearInputFrame();
  auto action = [&](AccountAction value) {
    library.readAccountForm(view);
    check(library.accountAction({view.account.ticket, view.form, value}) == CommandStatus::Accepted);
  };
  auto back = [&]() {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      const auto r = BookSyncPresentation::frame(renderer, true, false).back();
      const int x = r.x + r.width / 2, y = r.y + r.height / 2;
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
      return;
    }
#endif
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
  };
  auto capture = [&](const char* name) {
    check(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered);
    if (!std::strcmp(name, "account-busy")) {
      int x = 0, y = 0;
      // A service Busy snapshot alone did not prove the foreground had painted
      // it before C3 admission parked the framebuffer. Editable fields must go.
      check(accountFormControlCenter(0, x, y));
      check(!accountFormControlCenter(2, x, y));
      check(!accountFormControlCenter(5, x, y));
    }
    RenderLock lock;
    const auto path = std::filesystem::path(std::getenv("BOOKSYNC_ACCOUNT_CAPTURE")) / (std::string(name) + ".pgm");
    std::filesystem::create_directories(path.parent_path());
    FILE* out = std::fopen(path.c_str(), "wb");
    check(out != nullptr);
    std::fprintf(out, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, out);
    std::fclose(out);
  };
  if (f == 0) {
    check(Storage.mkdir("/.booksync") || Storage.exists("/.booksync"));
    networkAdmission().setReading(false);
    showHomeScene(renderer, mappedInputManager, library);
  }
  if (f == 8) {
    const auto account = library.accountView();
    check(account.available && account.accountSupported);
    check(library.selectService({account.ticket, account.service}) == CommandStatus::Accepted);
    showAccountForm(renderer, mappedInputManager, library);
  }
  if (f < 16) return true;
  library.readAccountForm(view);
  const bool resume = std::strcmp(mode, "resume") == 0 || std::strcmp(mode, "refresh") == 0;
  const bool expired = std::strcmp(mode, "expired") == 0;
  const bool cancel = std::strcmp(mode, "cancel") == 0;
  if (stage == 0 && f >= 24) {
    if (resume) {
      stage = 3;
      return true;
    }
    check(view.scene == AccountScene::Out);
    if (!std::strcmp(mode, "out")) {
      capture("account-out");
      captured = true;
    }
    action(AccountAction::Phone);
    stage = 1;
    settled = f;
    return true;
  }
  if (stage == 1 && f >= settled + 8) {
    check(view.scene == AccountScene::Manual && !view.phoneSupported);
    if (!std::strcmp(mode, "manual")) {
      capture("account-manual");
      captured = true;
    }
    const auto* origin = std::getenv("BOOKSYNC_ACCOUNT_ORIGIN");
    check(origin && std::strlen(origin) < entry.server.size());
    std::strcpy(entry.server.data(), origin);
    std::strcpy(entry.user.data(), "reader");
    std::strcpy(entry.password.data(), "C6-test-password");
    check(library.submitAccount({view.account.ticket, view.form, AccountAction::Manual}, entry) ==
          CommandStatus::Accepted);
    for (char c : entry.password) check(c == 0);
    stage = 2;
    settled = f;
    return true;
  }
  if (stage == 2 && view.scene == AccountScene::Busy && f >= settled + 8 && networkWorkerRunning() &&
      ((!cancel && std::strcmp(mode, "busy")) || Storage.exists("/started.flag"))) {
    if (!std::strcmp(mode, "busy") && !captured) {
      capture("account-busy");
      captured = true;
    }
    if (cancel) {
      back();
      stage = 6;
      settled = f;
      return true;
    }
    stage = 3;
  }
  if (stage == 2 && view.scene != AccountScene::Busy && !libraryAccountBusy()) stage = 3;
  if (stage == 3 && !libraryAccountBusy() && view.form) {
    if (!std::strcmp(mode, "failed") && !retried)
      check(view.scene == AccountScene::Failed);
    else if (!std::strcmp(mode, "old"))
      check(view.scene == AccountScene::Old);
    else if (!std::strcmp(mode, "malformed") || !std::strcmp(mode, "redirect") || !std::strcmp(mode, "truncated") ||
             !std::strcmp(mode, "corrupt") || !std::strcmp(mode, "origin-tamper"))
      check(view.scene == AccountScene::Failed);
    else
      check(view.scene == AccountScene::In && library.accountView().signedIn && KOREADER_STORE.getAccountSession());
    if (view.scene == AccountScene::In) {
      const auto account = library.accountView();
      check(account.syncSupported && account.catalogSupported);
      check(account.syncReady && account.catalogReady && view.account.syncReady && view.account.catalogReady);
    }
    settled = f;
    stage = 4;
  }
  if (stage == 4 && f >= settled + 8) {
    if (!std::strcmp(mode, "failed") && !retried) {
      capture("account-failed");
      captured = true;
      retried = true;
      action(AccountAction::Phone);
      stage = 1;
      settled = f;
      return true;
    }
    if (!std::strcmp(mode, "old")) {
      capture("account-old");
      captured = true;
    }
    if (!std::strcmp(mode, "in")) {
      capture("account-in");
      captured = true;
    }
    back();
    settled = f;
    stage = 5;
    return true;
  }
  if (stage == 5 && f >= settled + 8) {
    library.readAccountForm(view);
    check(view.form == 0);
    closed = accountFormPaints();
    if (expired && !retried) {
      showAccountForm(renderer, mappedInputManager, library);
      stage = 7;
      return true;
    }
    stage = 6;
    settled = f;
  }
  if (stage == 7 && view.scene == AccountScene::Expired && !libraryAccountBusy()) {
    check(!library.accountView().signedIn && !KOREADER_STORE.getAccountSession());
    stage = 8;
    settled = f;
  }
  if (stage == 8 && f >= settled + 8) {
    capture("account-expired");
    captured = true;
    retried = true;
    action(AccountAction::Phone);
    stage = 1;
    settled = f;
    return true;
  }
  if (stage == 6 && !baselineClosed && f >= settled + 8) {
    closed = accountFormPaints();
    baselineClosed = true;
  }
  if (stage == 6 && !libraryAccountBusy() && f >= settled + 16) {
    library.readAccountForm(view);
    check(view.form == 0);
    if (cancel) check(!library.accountView().signedIn && !KOREADER_STORE.getAccountSession());
    if (f >= settled + 24) {
      check(accountFormPaints() == closed);
      if (!std::strcmp(mode, "out") || !std::strcmp(mode, "manual") || !std::strcmp(mode, "busy") ||
          !std::strcmp(mode, "in") || !std::strcmp(mode, "failed") || !std::strcmp(mode, "old") || expired)
        check(captured);
      LOG_INF("C6", "C6 live native password PASS mode=%s captures=%u", mode, captured);
      std::fflush(nullptr);
      std::_Exit(0);
    }
  }
  return true;
}
}  // namespace accountPasswordScenario
