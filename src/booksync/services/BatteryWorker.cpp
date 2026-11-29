// SPDX-License-Identifier: GPL-3.0-or-later
#include "BatteryWorker.h"

#include <Logging.h>

#include <algorithm>
#include <cmath>
#include <ctime>

#include "BatteryCapture.h"
namespace booksync {
void BatteryWorker::retire() {
  journal_.reset();
  analyzer_.reset();
  published_ = {};
  previous_ = {};
  clock_ = {};
  row_ = count_ = anchor_ = chainStart_ = chainEnd_ = 0;
  used_ = 0;
  busy_ = recovering_ = previousKnown_ = chainKnown_ = false;
  availability_ = StatsCardState::NotSaved;
}
void BatteryWorker::begin(std::string_view path, ClockStatus status, bool hasLight) {
  retire();
  clock_ = projectClock(status.evidence, status.utcSeconds, status.local);
  hasLight_ = hasLight;
  if (!clock_.hasDateTime() || clock_.utcSeconds > UINT32_MAX) return;
  constexpr std::string_view Prefix = "/.crosspoint/battery_";
  if (path.empty()) return;
  if (!path.starts_with(Prefix) ||
      !battery::measurementDirectory(path.substr(Prefix.size()), directory_.data(), directory_.size()) ||
      path != std::string_view(directory_.data())) {
    end(StatsCardState::Unavailable);
    return;
  }
  journal_.emplace(directory_.data());
  const auto result = journal_->startRecovery(false);
  if (result == storage::JournalResult::NotFound) return;
  if (result != storage::JournalResult::Incomplete) {
    end(journal_->futureVersion() ? StatsCardState::Unsupported : StatsCardState::Unavailable);
    return;
  }
  busy_ = recovering_ = true;
}
bool BatteryWorker::end(StatsCardState state) {
  busy_ = recovering_ = false;
  availability_ = state;
  if (state != StatsCardState::Ready) published_ = {};
  analyzer_.reset();
  return true;
}
void BatteryWorker::segment(void* context, const battery::Segment& value) {
  auto& worker = *static_cast<BatteryWorker*>(context);
  if (!value.timeKnown || value.end <= value.start) {
    worker.chainKnown_ = false;
    worker.used_ = 0;
    return;
  }
  if (!worker.chainKnown_ || value.start != worker.chainEnd_) {
    worker.chainStart_ = value.start;
    worker.used_ = 0;
  }
  worker.chainKnown_ = true;
  worker.chainEnd_ = value.end;
  const uint32_t begin = worker.anchor_ > 7u * 86400u ? worker.anchor_ - 7u * 86400u : 0;
  const auto from = std::max(begin, value.start), to = std::min(worker.anchor_, value.end);
  if (to > from && value.state != battery::STATE_CHARGING && value.startPct > value.endPct)
    worker.used_ += double(value.startPct - value.endPct) * double(to - from) / double(value.end - value.start);
}
void BatteryWorker::observe(const battery::Record& value) {
  const bool known = value.t > 0 && !(value.flags & battery::FLAG_APPROX_TIME) && value.kind != battery::KIND_GAP;
  const bool usb = (value.flags & battery::FLAG_USB) != 0;
  if (!known ||
      (previousKnown_ && (value.t < previous_.t ||
                          (value.kind == battery::KIND_BOOT &&
                           (previous_.kind != battery::KIND_SLEEP || value.resetClass() != battery::RESET_CONTINUE)) ||
                          (((previous_.flags & battery::FLAG_USB) != 0) != usb && value.kind != battery::KIND_CHARGE)))) {
    published_.lastChargeKnown = false;
    published_.lastChargeUtc = 0;
  }
  if (known && previousKnown_ && value.t >= previous_.t && value.kind == battery::KIND_CHARGE && usb &&
      !(previous_.flags & battery::FLAG_USB)) {
    published_.lastChargeKnown = true;
    published_.lastChargeUtc = value.t;
  }
  if (known) {
    published_.measuredAt = value.t;
    published_.measuredTimeKnown = true;
  }
  previous_ = value;
  previousKnown_ = known;
  analyzer_->add(value);
  if (!known) {
    chainKnown_ = false;
    used_ = 0;
  }
}
void BatteryWorker::refreshClock(ClockStatus status) {
  clock_ = projectClock(status.evidence, status.utcSeconds, status.local);
  published_.lastChargeLocalKnown = false;
  published_.lastChargeLocal = {};
  if (!clock_.hasDateTime() || !published_.lastChargeKnown || !published_.lastChargeUtc ||
      published_.lastChargeUtc > static_cast<uint64_t>(clock_.utcSeconds))
    return;
  const auto instant = static_cast<time_t>(published_.lastChargeUtc);
  tm date{};
  if (!localtime_r(&instant, &date)) return;
  const auto normalized =
      projectClock(clock_.evidence, static_cast<int64_t>(instant),
                   {static_cast<uint16_t>(date.tm_year + 1900), static_cast<uint8_t>(date.tm_mon + 1),
                    static_cast<uint8_t>(date.tm_mday), 0, static_cast<uint8_t>(date.tm_hour),
                    static_cast<uint8_t>(date.tm_min), static_cast<uint8_t>(date.tm_sec)});
  if (normalized.hasDateTime()) {
    published_.lastChargeLocal = normalized.local;
    published_.lastChargeLocalKnown = true;
  }
}
bool BatteryWorker::tick() {
  if (!busy_) return false;
  if (recovering_) {
    const auto result = journal_->recoverStep();
    if (result == storage::JournalResult::Incomplete) return false;
    if (result != storage::JournalResult::Ok)
      return end(journal_->futureVersion() ? StatsCardState::Unsupported : StatsCardState::Unavailable);
    recovering_ = false;
    count_ = journal_->count();
    if (journal_->capped() || count_ > storage::BatteryJournal::MaxEvents) return end(StatsCardState::Oversize);
    published_.saved = true;
    anchor_ = static_cast<uint32_t>(clock_.utcSeconds);
    if (count_) {
      battery::Record latest;
      if (journal_->read(count_ - 1, latest) != storage::JournalResult::Ok) return end(StatsCardState::Unavailable);
      if (latest.t > anchor_) return end(StatsCardState::Unavailable);
      if (latest.t && !(latest.flags & battery::FLAG_APPROX_TIME) && latest.kind != battery::KIND_GAP &&
          anchor_ - latest.t <= 120)
        anchor_ = latest.t;
    }
    battery::Config config;
    config.hasLight = hasLight_;
    config.utcOffsetMin = clock_.utcOffsetSeconds / 60;
    analyzer_.emplace(config, anchor_, segment, nullptr, this);
    return false;
  }
  if (row_ < count_) {
    battery::Record value;
    if (journal_->read(row_++, value) != storage::JournalResult::Ok ||
        value.t > static_cast<uint64_t>(clock_.utcSeconds))
      return end(StatsCardState::Unavailable);
    observe(value);
    return false;
  }
  analyzer_->finish();
  published_.measured = battery::summarize(*analyzer_);
  published_.weekKnown = anchor_ >= 7u * 86400u && chainKnown_ && chainStart_ <= anchor_ - 7u * 86400u &&
                         chainEnd_ >= anchor_ && std::isfinite(used_) && used_ >= 0 && used_ <= 10000;
  if (published_.weekKnown) published_.weekUsedHundredths = static_cast<uint64_t>(std::llround(used_ * 100));
  refreshClock(clock_);
  return end(StatsCardState::Ready);
}
}  // namespace booksync
