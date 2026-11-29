// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <BookmarkStore.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "activities/RenderLock.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "booksync/reader/Bridge.h"
#include "booksync/services/Account.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
inline void runLibrarySyncScenario() {
  const auto* mode = std::getenv("BOOKSYNC_LIBRARY_SYNC_SCENARIO");
  if (!mode) return;
  using namespace booksync;
  const auto* origin = std::getenv("BOOKSYNC_LIVE_ORIGIN");
  const auto* user = std::getenv("BOOKSYNC_LIVE_USER");
  const auto* key = std::getenv("BOOKSYNC_LIVE_KEY");
  const char* bookPath = std::getenv("BOOKSYNC_LIBRARY_SYNC_BOOK");
  if (!bookPath) bookPath = "/Synthetic.epub";
  if (!std::strcmp(mode, "copy-recovery")) {
    const bool recovered = Storage.exists(bookPath) && !networkAdmission().busy();
    LOG_INF("BSC", "BookSync Library sync scenario %s; local boot recovery without credentials",
            recovered ? "PASS" : "FAIL");
    std::fflush(nullptr);
    std::_Exit(recovered ? 0 : 1);
  }
  static Account account(defaultServerAdapter());
  static CredentialCapture capture;
  char secret[32]{};
  bool ok = origin && user && key && std::strlen(key) == sizeof(secret);
  if (ok) std::memcpy(secret, key, sizeof(secret));
  ok = ok && capture.capture(LoginKind::Sync, origin, user, secret, sizeof(secret), true);
  ok = ok && account.restoreLogin(capture, account.snapshot().ticket) == AuthError::None;
  AccountView view;
  view.ticket = account.snapshot().ticket;
  view.service = 1;
  view.available = view.syncSupported = view.syncReady = true;
  publishAccountView(view);
  initializeLibrarySync(account, defaultServerAdapter());
  enterLocalLibrary();
  auto& library = offlineLibrary();
  setNetworkReading(true);
  ok = ok && library.selectService({view.ticket, 1}) == CommandStatus::Accepted;
  ok = ok && library.submit(Intent::Sync) == CommandStatus::Accepted;
  for (unsigned i = 0; i < 5; ++i) librarySyncTick();
  ok = ok && !networkAdmission().busy();
  setNetworkReading(false);
  bool started = false, settled = false;
  const auto before = std::chrono::steady_clock::now();
  while (ok && std::chrono::steady_clock::now() - before < std::chrono::seconds(90)) {
    networkAdmissionTick();
    librarySyncTick();
    started = started || networkAdmission().busy();
    if (started && !librarySyncBusy() && !networkAdmission().busy()) {
      settled = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  const auto summary = library.catalogSummary();
  const bool unknownClock = !std::strcmp(mode, "read-unknown-clock");
  const bool read = unknownClock || !std::strcmp(mode, "read");
  const bool cachedCopy = !std::strcmp(mode, "copy");
  const bool success = read || cachedCopy || !std::strcmp(mode, "success");
  ok = ok && started && settled && (cachedCopy || summary.online == success);
  if (success) ok = ok && summary.books.availability == Availability::Ready && summary.books.value > 0;
  if (std::getenv("BOOKSYNC_LIBRARY_SYNC_SAVED"))
    ok = ok && summary.books.availability == Availability::Ready && summary.books.value > 0;
  if (ok && success) {
    // Exercise F21 and actual remote BookKey opening through Library only.
    static QueryRequest query;
    static QueryResult result;
    query = {};
    query.requestId = 701;
    query.filter.where = QueryWhere::OnDevice;
    ok = library.requestQuery(query);
    for (unsigned tick = 0; ok && tick < 1000; ++tick) {
      workLocalLibrary();
      library.readQuery(result);
      if (!result.pending && result.availability == Availability::Ready) break;
    }
    ok = ok && !result.pending && result.availability == Availability::Ready && result.count == 1 &&
         result.entries[0].onDevice == QueryTruth::Yes;
    if (ok) {
      ok = library.open(result.entries[0].book.key) == CommandStatus::Accepted;
      workLocalLibrary();
      std::string resolved;
      ok = ok && takeIndexedOpenRequest(resolved) && resolved == bookPath;
    }
    library.retireQuery(query.requestId);
  }
  if (ok && read) {
    setNetworkReading(true);
    if (!unknownClock) trustedtime::adopt(1735689600);
    {
      RenderLock lock;
      reader::Bridge capture;
      capture.open(bookPath, 1);
      ReadingStatsDateTime start{{2025, 1, 1}, 0, 0, 0}, end{{2025, 1, 1}, 0, 0, 3};
      capture.startPage(start, 48, 0, 10, 100, 1000, 10000);
      capture.acceptPage(end, 48, 3);
      reader::Sample sample;
      sample.page = 10;
      sample.pages = 100;
      sample.totalSeconds = sample.sessionSeconds = 3;
      capture.observe(sample, "/.booksync/synthetic-reader-cache");
      ok = ok && capture.lastObservation().nativeOpen && bool(capture.lastObservation().observedAt) != unknownClock;
      BookmarkStore bookmarks;
      ok = ok && bookmarks.loadForBook(bookPath, "Synthetic", "Fixture", "epub");
      const auto added = bookmarks.addBookmark(0, 0.1f, 100, "Synthetic chapter", 1, "Synthetic passage");
      ok = ok && added == BookmarkStore::AddResult::Added && !bookmarks.getBookmarks().empty();
      if (ok) {
        const auto stamp = bookmarks.getBookmarks()[bookmarks.getBookmarks().size() - 1].timestamp;
        ok = unknownClock ? stamp == 0 : stamp >= 946684800U;
      }
      bookmarks.unload();
      capture.observe(sample, "/.booksync/synthetic-reader-cache", true);
    }
    setNetworkReading(false);
    if (const auto* cut = std::getenv("BOOKSYNC_LIBRARY_SYNC_CUT_AFTER_READ"))
      setenv("BOOKSYNC_LIBRARY_SYNC_PHASE_CUT", cut, 1);
    ok = ok && library.submit(Intent::Sync) == CommandStatus::Accepted;
    started = settled = false;
    const auto readingStart = std::chrono::steady_clock::now();
    while (ok && std::chrono::steady_clock::now() - readingStart < std::chrono::seconds(90)) {
      networkAdmissionTick();
      librarySyncTick();
      started = started || networkAdmission().busy();
      if (started && !librarySyncBusy() && !networkAdmission().busy()) {
        settled = true;
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ok = ok && started && settled && library.catalogSummary().online;
  }
  LOG_INF("BSS", "BookSync Library sync scenario %s; started=%u settled=%u online=%u books=%u", ok ? "PASS" : "FAIL",
          started, settled, summary.online, summary.books.value);
  std::fflush(nullptr);
  std::_Exit(ok ? 0 : 1);
}
