// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>

#include <filesystem>

#include "PanelCapture.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RefreshControl.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/RefreshScreen.h"
namespace refreshLookScenario {
inline FILE* labels = nullptr;
inline void ink(Rect, const char* text, bool) {
  if (labels) fprintf(labels, "%s\n", text);
}
inline void require(bool ok) {
  if (!ok) {
    LOG_ERR("BSC", "Refresh fixture failed");
    std::_Exit(2);
  }
}
inline void capture(const char* root, const char* name) {
  std::filesystem::create_directories(root);
  const auto path = std::filesystem::path(root) / name;
  labels = fopen((path.string() + ".txt").c_str(), "w");
  require(labels);
  BookSyncPresentation::setGeometrySink(ink);
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered);
  RenderLock lock;
  BookSyncPresentation::setGeometrySink(nullptr);
  fclose(labels);
  labels = nullptr;
  auto* file = fopen((path.string() + ".pgm").c_str(), "wb");
  require(file);
  panelCapture::write(file, renderer);
  fclose(file);
}
inline booksync::RefreshView durableProgress() {
  using namespace booksync;
  struct Work {
    storage::ProjectionStore store{7, 1, {"fixture-server", "fixture-account"}};
    CatalogRow row{};
    storage::IndexRecord record{};
    CatalogCheckpoint cp{};
    RefreshProgress progress;
  };
  auto work = makeUniqueNoThrow<Work>();
  require(bool(work));
  require(work->store.begin());
  strcpy(work->record.title.data(), "Synthetic");
  for (unsigned n = 1; n <= 7600; ++n) {
    snprintf(work->row.alias.data(), work->row.alias.size(), "%u", n);
    strcpy(work->row.title.data(), "Synthetic");
    snprintf(work->row.authors[0].data(), work->row.authors[0].size(), "Distinct author %u", n);
    work->row.authorCount = 1;
    require(work->store.append(work->row, work->record));
    if (n == 7200 || n == 7600) {
      work->cp.rows = n;
      work->cp.lastId = n;
      work->cp.total = 10020;
      snprintf(work->cp.cursor.data(), work->cp.cursor.size(), "%u", n);
      require(work->store.checkpoint(work->cp));
      work->progress.sample(RefreshStep::Inventory, n, 10020, uint8_t(n * 10 / 10020), n == 7200 ? 1000 : 5000);
    }
  }
  work->store.cancel();
  work->cp = {};
  require(work->store.beginResume(work->cp, work->row));
  require(work->cp.rows == 7600 && work->cp.total == 10020);
  work->store.cancel();
  return work->progress.read();
}
inline bool tick() {
  const auto* directory = getenv("BOOKSYNC_REFRESH_LOOK");
  if (!directory) return false;
  static unsigned stage = 0, frames = 0;
  static uint32_t pauseAt = 0;
  if (getenv("BOOKSYNC_REFRESH_RESTART_PROBE")) {
    if (stage == 0) {
      booksync::setRefreshFixture({});
      booksync::showLibraryRefresh(renderer, mappedInputManager);
      booksync::refreshRestartProbeFixture();
      ++stage;
      return true;
    }
    if (!activityManager.isCurrentActivityNamed("Library refresh")) return true;
    if (stage == 1) {
      capture(directory, "restart-preparing");
      ++stage;
      return true;
    }
    booksync::advanceRefreshFixture();
    if (booksync::libraryRefreshView().step == booksync::RefreshStep::Memory) {
      require(booksync::storage::RefreshControl::resumedBoot);
      require(!(booksync::storage::RefreshControl::flags() & booksync::storage::RefreshControl::Pending));
      LOG_INF("BSC", "Real warm process restart: persisted latch stops second reboot PASS");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (++frames < 20) return true;
  frames = 0;
  if (stage == 0) {
    booksync::setRefreshFixture(durableProgress());
    booksync::showLibraryRefresh(renderer, mappedInputManager);
    ++stage;
    return true;
  }
  if (!activityManager.isCurrentActivityNamed("Library refresh")) return true;
  if (stage == 1) {
    capture(directory, "progress");
    booksync::refreshMemoryFixture(false);
    ++stage;
    return true;
  }
  if (stage == 2) {
    capture(directory, "preparing");
    using C = booksync::storage::RefreshControl;
    require(C::flags() & C::Pending);
    require(C::flags() & C::Spent);
    if (getenv("BOOKSYNC_REFRESH_REAL_RESTART")) {
      booksync::advanceRefreshFixture();
      return true;
    }
    booksync::libraryRefreshCancel();
    require(!(C::flags() & C::Pending));
    booksync::refreshMemoryFixture(true);
    pauseAt = millis();
    ++stage;
    return true;
  }
  if (stage == 3) {
    if (uint32_t(millis() - pauseAt) < 800) return true;
    booksync::advanceRefreshFixture();
    require(booksync::libraryRefreshView().step == booksync::RefreshStep::Memory);
    capture(directory, "memory-pause");
    require(!(booksync::storage::RefreshControl::flags() & booksync::storage::RefreshControl::Pending));
    LOG_INF("BSC", "Refresh device-look: durable counters, preparation cancellation and spent memory pause PASS");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace refreshLookScenario
