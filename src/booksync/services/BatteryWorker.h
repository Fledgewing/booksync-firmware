// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <optional>

#include "Clock.h"
#include "booksync/storage/BatteryJournal.h"
#include "widgets/Battery.h"
namespace booksync {
// Optional Home-lifetime fixed workspace; no journal handle survives a tick.
class BatteryWorker {
 public:
  void begin(std::string_view, ClockStatus, bool hasLight);
  bool tick();
  void retire();
  void refreshClock(ClockStatus);
  const BatteryEvidence& evidence() const { return published_; }
  StatsCardState availability() const { return availability_; }
  bool busy() const { return busy_; }

 private:
  std::array<char, 128> directory_{};
  std::optional<storage::BatteryJournal> journal_;
  std::optional<battery::Analyzer> analyzer_;
  BatteryEvidence published_{};
  battery::Record previous_{};
  ClockStatus clock_{};
  uint32_t row_ = 0, count_ = 0, anchor_ = 0, chainStart_ = 0, chainEnd_ = 0;
  double used_ = 0;
  bool busy_ = false, recovering_ = false, previousKnown_ = false, chainKnown_ = false, hasLight_ = false;
  StatsCardState availability_ = StatsCardState::NotSaved;
  static void segment(void*, const battery::Segment&);
  void observe(const battery::Record&);
  bool end(StatsCardState);
};
static_assert(sizeof(BatteryWorker) <= 3072);
}  // namespace booksync
