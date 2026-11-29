// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Clock.h"
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/reader/Capture.h"
#include "booksync/storage/Index.h"
#include "booksync/storage/PageJournal.h"
namespace booksync {
struct HistoricDay {
  uint64_t start = 0, end = 0;
  int16_t year = 0;
  uint8_t month = 0, day = 0;
};
bool previousYearDay(ClockStatus, HistoricDay&);
// Read-only worker over the original dated observations and exact F09 paths.
// Hashes only locate possible joins; every match compares the complete path.
// One optional Home allocation, no catalog/path array or file retained between ticks.
class NativeYearAgoWorker {
 public:
  explicit NativeYearAgoWorker(storage::Index& index, const char* pages = "/.booksync/pages",
                               storage::PublishPaths opens = {"/.booksync/reader.journal",
                                                              "/.booksync/reader.journal.tmp",
                                                              "/.booksync/reader.journal.bak"})
      : index_(index), pages_(pages), opens_(opens) {}
  bool begin(ClockStatus);
  bool tick();
  void retire();
  bool busy() const { return stage_ != Stage::Done; }
  const YearAgoWidget& result() const { return published_; }

 private:
  enum class Stage : uint8_t { Done, RecoverPages, RecoverOpens, ReadOpens, ReadIndex, Join, ReadVisits, Rank };
  struct Open {
    uint64_t id = 0;
    uint32_t hash = 0, ordinal = 0;
    uint16_t format = 0;
    bool matched = false;
  };
  struct Total {
    uint64_t seconds = 0, last = 0;
    uint32_t ordinal = 0, stop = 0, pages = 0;
    uint8_t percent = 0;
    bool stopKnown = false;
  };
  storage::Index& index_;
  storage::PageJournal pages_;
  storage::LifecycleJournal opens_;
  std::array<Open, 64> map_{};
  std::array<Total, 64> totals_{};
  std::array<char, 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                       storage::LifecycleJournal::MaxCheckpoint>
      bytes_{};
  storage::IndexRecord book_{};
  std::array<char, 1025> bestPath_{};
  storage::JournalEntry entry_{};
  reader::OpenCapture opened_{};
  YearAgoWidget published_{};
  HistoricDay day_{};
  Provenance frozen_{};
  uint64_t after_ = 0, gapStart_ = 0;
  uint32_t bookCount_ = 0, bookAt_ = 0, bookHash_ = 0, row_ = 0, rows_ = 0, joins_ = 0;
  uint8_t openCount_ = 0, totalCount_ = 0, joinAt_ = 0, rankAt_ = 0, best_ = 0;
  bool gap_ = false;
  Stage stage_ = Stage::Done;
  bool finish(PersonalCardState);
  bool readOpen();
  bool joinBook();
  bool readVisit();
  bool publishSelection();
  bool rankSelection();
  static uint32_t pathHash(std::string_view);
};
static_assert(sizeof(NativeYearAgoWorker) <= 16 * 1024);
}  // namespace booksync
