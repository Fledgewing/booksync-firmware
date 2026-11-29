// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "booksync/services/NativeYearAgo.h"
namespace datedHistoryScenario {
using namespace booksync;
using namespace booksync::storage;
inline void require(bool okay) {
  if (!okay) {
    LOG_ERR("BSYA", "Dated native history scenario failed");
    std::fflush(nullptr);
    std::_Exit(21);
  }
}
inline void run() {
  if (!std::getenv("BOOKSYNC_DATED_HISTORY_PROBE")) return;
  setenv("TZ", "UTC0", 1);
  tzset();
  // Simulator-only fixture ownership, separate from the native reader's files.
  struct Fixture {
    Index index{
        {"/.booksync/dated-fixture/index", "/.booksync/dated-fixture/index.tmp", "/.booksync/dated-fixture/index.bak"},
        "/.booksync/dated-fixture/a",
        "/.booksync/dated-fixture/b"};
    LifecycleJournal opens{
        {"/.booksync/dated-fixture/opens", "/.booksync/dated-fixture/opens.tmp", "/.booksync/dated-fixture/opens.bak"}};
    PageJournal pages{"/.booksync/dated-fixture/pages"}, gaps{"/.booksync/dated-fixture/gaps"};
    reader::Capture capture{opens};
    IndexRecord book{};
  };
  static Fixture fixture;
  auto& f = fixture;
  constexpr PublishPaths opens{"/.booksync/dated-fixture/opens", "/.booksync/dated-fixture/opens.tmp",
                               "/.booksync/dated-fixture/opens.bak"};
  require(Storage.mkdir("/.booksync") || Storage.exists("/.booksync"));
  require(Storage.mkdir("/.booksync/dated-fixture") || Storage.exists("/.booksync/dated-fixture"));
  require(f.index.begin({1, 1, 0, 1}));
  std::snprintf(f.book.path.data(), f.book.path.size(), "/synthetic-history.txt");
  std::snprintf(f.book.title.data(), f.book.title.size(), "Historic native book");
  require(f.index.append(f.book));
  require(f.index.commit());
  require(f.opens.recover() == JournalResult::Ok);
  require(f.capture.open(f.book.path.data(), 3) == JournalResult::Ok);
  require(f.pages.recover() == JournalResult::Ok);
  require(f.pages.append({f.capture.id(), 1764288060, 1, 120, 0, 6, 20, 0, 7, 20, 0}) == JournalResult::Ok);
  auto worker = makeUniqueNoThrow<NativeYearAgoWorker>(f.index, "/.booksync/dated-fixture/pages", opens);
  require(bool(worker));
  const ClockStatus clock{ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}};
  auto finish = [&]() {
    unsigned ticks = 0;
    while (worker->busy() && ticks++ < 5000) worker->tick();
    require(!worker->busy());
  };
  require(worker->begin(clock));
  finish();
  require(worker->result().status.state == PersonalCardState::Ready && worker->result().seconds == 120 &&
          worker->result().stopKnown && worker->result().stop == 7);
  require(worker->begin({}));
  require(!worker->busy() && !worker->result().secondsKnown);
  worker = makeUniqueNoThrow<NativeYearAgoWorker>(f.index, "/.booksync/dated-fixture/missing", opens);
  require(bool(worker));
  require(worker->begin(clock));
  finish();
  require(worker->result().status.state == PersonalCardState::NotSaved &&
          !Storage.exists("/.booksync/dated-fixture/missing"));
  worker = makeUniqueNoThrow<NativeYearAgoWorker>(f.index, "/.booksync/dated-fixture/pages", opens);
  require(bool(worker));
  require(worker->begin(clock));
  require(f.index.begin({2, 1, 0, 2}));
  require(f.index.append(f.book));
  require(f.index.commit());
  worker->tick();
  require(!worker->busy() && worker->result().status.state == PersonalCardState::Unavailable);
  require(f.pages.append({999, 1764288200, 2, 600, 0, 8, 20, 0, 9, 20, 0}) == JournalResult::Ok);
  require(worker->begin(clock));
  finish();
  require(worker->result().status.state == PersonalCardState::NotSaved);
  require(f.gaps.recover() == JournalResult::Ok);
  require(f.gaps.append({f.capture.id(), 1764288060, 1, 120, 0, 6, 20, 0, 7, 20, 0}) == JournalResult::Ok);
  require(f.gaps.append({0, 1764288300, 2, 0, 0, 0, 0, 0, 0, 0, PageEvent::Gap}) == JournalResult::Ok);
  worker = makeUniqueNoThrow<NativeYearAgoWorker>(f.index, "/.booksync/dated-fixture/gaps", opens);
  require(bool(worker));
  require(worker->begin(clock));
  finish();
  require(worker->result().status.state == PersonalCardState::NotSaved);
  HistoricDay day;
  require(previousYearDay({ClockEvidence::LiveRtc, 1709208000, 0, {2024, 2, 29, 4, 12, 0, 0}}, day));
  require(day.year == 2023 && day.month == 2 && day.day == 28);
  LOG_INF("BSYA", "BookSync dated history PASS: seven actual-HAL cases, no reader changes");
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace datedHistoryScenario
