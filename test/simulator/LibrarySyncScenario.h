// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <BookmarkStore.h>
#include <Epub.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "LiveCatalogScenario.h"
#include "activities/RenderLock.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "booksync/reader/Bridge.h"
#include "booksync/services/Account.h"
#include "booksync/services/Layout.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
inline void runLibrarySyncScenario() {
  const auto* mode = std::getenv("BOOKSYNC_LIBRARY_SYNC_SCENARIO");
  if (!mode) return;
  using namespace booksync;
  // Smoke setup intentionally skips SDL; gray proof needs its real compositor.
  if (std::getenv("BOOKSYNC_REALISTIC_COVERS")) display.begin();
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
  if (const char* paths = std::getenv("BOOKSYNC_NATIVE_COVER_PATHS")) {
    const auto output = std::filesystem::path(std::getenv("BOOKSYNC_LIVE_CATALOG_CAPTURES")) / "native-covers";
    std::filesystem::create_directories(output);
    unsigned n = 0;
    for (std::string_view rest(paths); !rest.empty();) {
      const auto end = rest.find('\n');
      const std::string path(rest.substr(0, end));
      Epub epub(path, "/.crosspoint");
      // Exercise the actual JPEG/PNG decoder, scaler and ditherer used on device.
      if (!epub.load(true, true, Epub::XLocationLoadMode::Skip) ||
          !epub.generateCoverBmp(false, nullptr, 0, ImageToneProfile::Even))
        std::_Exit(42);
      std::filesystem::copy_file(
          std::string(std::getenv("CROSSPOINT_SIM_SD")) + epub.getCoverBmpPath(false, ImageToneProfile::Even),
          output / (std::to_string(n++) + ".bmp"), std::filesystem::copy_options::overwrite_existing);
      if (end == rest.npos) break;
      rest.remove_prefix(end + 1);
    }
    LOG_INF("BSC", "Native JPEG/PNG cover cache generation PASS: %u images", n);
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
  std::snprintf(view.serviceLabel.data(), view.serviceLabel.size(), "%s", defaultServerAdapter().serviceLabel());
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
  const bool totalsMode = !std::strcmp(mode, "totals");
  while (ok && std::chrono::steady_clock::now() - before < std::chrono::seconds(totalsMode ? 180 : 90)) {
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
  const bool success = totalsMode || read || cachedCopy || !std::strcmp(mode, "success");
  ok = ok && started && settled && (totalsMode || cachedCopy || summary.online == success);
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
    ok = ok && !result.pending && result.availability == Availability::Ready &&
         (totalsMode ? result.matchedBooks == std::strtoul(std::getenv("BOOKSYNC_EXPECT_LINKED"), nullptr, 10)
                     : result.count == 1) &&
         result.entries[0].onDevice == QueryTruth::Yes;
    if (ok && totalsMode && std::getenv("BOOKSYNC_REVIEW_CLEAN") && std::string_view(Layout::deviceClass()) != "x3") {
      static CoverBitmap bitmap;
      const auto key = result.entries[0].book.key;
      ok = library.requestCover(key) == CommandStatus::Accepted;
      for (unsigned n = 0; n < 2048 && !library.coverReference(key).id; ++n) workLocalLibrary();
      ok = ok && library.readGrayscaleCover(library.coverReference(key), bitmap) && bitmap.bitsPerPixel == 2 &&
           bitmap.width && bitmap.width <= CoverTileWidth && bitmap.height && bitmap.height <= CoverTileHeight;
      LOG_INF("BSC", "Live native cached cover %s", ok ? "PASS" : "FAIL");
    }
    if (ok) {
      ok = library.open(result.entries[0].book.key) == CommandStatus::Accepted;
      workLocalLibrary();
      std::string resolved;
      ok = ok && takeIndexedOpenRequest(resolved) &&
           (totalsMode ? !resolved.empty() && Storage.exists(resolved.c_str()) : resolved == bookPath);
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
  if (totalsMode && ok) {
    for (unsigned n = 0; n < 10000 && library.catalogSummary().linked.availability != Availability::Ready; ++n)
      workLocalLibrary();
    const auto counts = library.catalogSummary();
    const CatalogCount values[] = {counts.books, counts.authors, counts.series, counts.collections, counts.linked};
    const char* expected[] = {"BOOKSYNC_EXPECT_BOOKS", "BOOKSYNC_EXPECT_AUTHORS", "BOOKSYNC_EXPECT_SERIES",
                              "BOOKSYNC_EXPECT_COLLECTIONS", "BOOKSYNC_EXPECT_LINKED"};
    for (unsigned n = 0; n < 5; ++n) {
      const auto* value = std::getenv(expected[n]);
      ok = ok && value && values[n].availability == Availability::Ready &&
           values[n].value == std::strtoul(value, nullptr, 10);
    }
    LOG_INF("BSC", "Live catalog totals: books=%u authors=%u series=%u collections=%u linked=%u", counts.books.value,
            counts.authors.value, counts.series.value, counts.collections.value, counts.linked.value);
    // Recovery must publish the same counts without a second network operation.
    leaveLocalLibrary();
    enterLocalLibrary(&defaultServerAdapter());
    const auto recovered = library.catalogSummary();
    ok = ok && recovered.authors.value == counts.authors.value &&
         recovered.collections.value == counts.collections.value;
    if (ok) {
      liveCatalogScenario::active = true;
      return;
    }
  }
  LOG_INF("BSS", "BookSync Library sync scenario %s; started=%u settled=%u online=%u books=%u", ok ? "PASS" : "FAIL",
          started, settled, summary.online, summary.books.value);
  std::fflush(nullptr);
  std::_Exit(ok ? 0 : 1);
}
