// SPDX-License-Identifier: GPL-3.0-or-later
// Calendar/visit semantics follow BookSync DevicePersonalReading.kt (MIT).
#include "NativeYearAgo.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>
#include <ctime>

#include "Clock.h"
namespace booksync {
bool previousYearDay(ClockStatus clock, HistoricDay& out) {
  out = {};
  const auto checked = projectClock(clock.evidence, clock.utcSeconds, clock.local);
  if (!checked.hasDateTime() || checked.utcOffsetSeconds != clock.utcOffsetSeconds) return false;
  const time_t now = time_t(clock.utcSeconds);
  tm local{};
  if (!localtime_r(&now, &local) || local.tm_year + 1900 != clock.local.year || local.tm_mon + 1 != clock.local.month ||
      local.tm_mday != clock.local.day || local.tm_hour != clock.local.hour || local.tm_min != clock.local.minute)
    return false;
  const int year = clock.local.year - 1, month = clock.local.month;
  const int day = month == 2 && clock.local.day == 29 ? 28 : clock.local.day;
  local = {};
  local.tm_year = year - 1900;
  local.tm_mon = month - 1;
  local.tm_mday = day;
  local.tm_isdst = -1;
  const auto start = mktime(&local);
  if (start < 0 || local.tm_year + 1900 != year || local.tm_mon + 1 != month || local.tm_mday != day) return false;
  local.tm_mday += 1;
  local.tm_hour = local.tm_min = local.tm_sec = 0;
  local.tm_isdst = -1;
  const auto end = mktime(&local);
  if (end <= start || end - start > 27 * 3600) return false;
  out = {uint64_t(start), uint64_t(end), int16_t(year), uint8_t(month), uint8_t(day)};
  return true;
}
uint32_t NativeYearAgoWorker::pathHash(std::string_view path) {
  uint32_t value = 2166136261u;
  for (unsigned char c : path) {
    value ^= c;
    value *= 16777619u;
  }
  return value;
}
void NativeYearAgoWorker::retire() {
  published_.clear();
  published_.status.bytes = sizeof(published_);
  map_.fill({});
  totals_.fill({});
  after_ = gapStart_ = 0;
  bookCount_ = bookAt_ = bookHash_ = row_ = rows_ = joins_ = 0;
  openCount_ = totalCount_ = joinAt_ = rankAt_ = best_ = 0;
  bestPath_.fill(0);
  gap_ = false;
  stage_ = Stage::Done;
}
bool NativeYearAgoWorker::finish(PersonalCardState state) {
  stage_ = Stage::Done;
  published_.clear();
  published_.status.bytes = sizeof(published_);
  published_.status.state = state;
  if (state == PersonalCardState::Unavailable || state == PersonalCardState::Oversize)
    LOG_ERR("BSYA", "Native dated history unavailable: %u", unsigned(state));
  return true;
}
bool NativeYearAgoWorker::begin(ClockStatus clock) {
  retire();
  if (!previousYearDay(clock, day_) || !index_.ready()) return true;
  frozen_ = index_.provenance();
  bookCount_ = index_.count();
  if (frozen_.owner || bookCount_ > storage::Index::MaxBooks) return finish(PersonalCardState::Unsupported);
  const auto recovery = pages_.beginReadRecovery();
  if (recovery == storage::JournalResult::NotFound) return true;
  if (recovery != storage::JournalResult::Incomplete) return finish(PersonalCardState::Unavailable);
  stage_ = Stage::RecoverPages;
  return true;
}
bool NativeYearAgoWorker::readOpen() {
  uint64_t id = 0;
  const auto next = opens_.next("native", "local-unbound", after_, id);
  if (next == storage::JournalResult::NotFound) {
    stage_ = openCount_ ? Stage::ReadIndex : Stage::ReadVisits;
    return true;
  }
  if (next != storage::JournalResult::Ok || id <= after_) return finish(PersonalCardState::Unavailable);
  after_ = id;
  if (opens_.read(id, entry_, bytes_.data(), bytes_.size()) != storage::JournalResult::Ok)
    return finish(PersonalCardState::Unavailable);
  if (entry_.document != "native-source") return true;
  if (!reader::Capture::decodeOpen(entry_.payload, opened_)) return finish(PersonalCardState::Unavailable);
  if (openCount_ == map_.size()) return finish(PersonalCardState::Oversize);
  map_[openCount_++] = {id, pathHash(opened_.path), 0, opened_.format, false};
  return true;
}
bool NativeYearAgoWorker::joinBook() {
  while (joinAt_ < openCount_ && (map_[joinAt_].matched || map_[joinAt_].hash != bookHash_)) ++joinAt_;
  if (joinAt_ == openCount_) {
    ++bookAt_;
    stage_ = Stage::ReadIndex;
    return true;
  }
  auto& candidate = map_[joinAt_++];
  // Full equality is required even for maliciously colliding path hashes. Bound
  // excessive collision work separately from the 10k-row catalog capacity.
  if (++joins_ > 1024) return finish(PersonalCardState::Oversize);
  if (opens_.read(candidate.id, entry_, bytes_.data(), bytes_.size()) != storage::JournalResult::Ok ||
      !reader::Capture::decodeOpen(entry_.payload, opened_))
    return finish(PersonalCardState::Unavailable);
  if (opened_.path == std::string_view(book_.path.data())) {
    if (opened_.bound && !(opened_.binding.source == book_.source)) return true;
    candidate.ordinal = bookAt_;
    candidate.matched = true;
  }
  return true;
}
bool NativeYearAgoWorker::readVisit() {
  if (row_ == rows_) {
    if (gap_ && gapStart_ < day_.end) return finish(PersonalCardState::NotSaved);
    if (!totalCount_) return finish(PersonalCardState::NotSaved);
    stage_ = Stage::Rank;
    return true;
  }
  storage::PageEvent event;
  if (pages_.read(row_++, event) != storage::JournalResult::Ok) return finish(PersonalCardState::Unavailable);
  if (event.flags & storage::PageEvent::Gap) {
    gap_ = true;
    gapStart_ = event.start;
    return true;
  }
  if (gap_) {
    if (gapStart_ < day_.end && event.start > day_.start) return finish(PersonalCardState::NotSaved);
    gap_ = false;
  }
  const auto end = event.start + std::min<uint32_t>(event.seconds, 86400);
  if (event.start >= day_.end || end <= day_.start) return true;
  const uint64_t seconds = std::min(end, day_.end) - std::max(event.start, day_.start);
  const Open* opened = nullptr;
  for (unsigned i = 0; i < openCount_; ++i)
    if (map_[i].id == event.open) {
      opened = &map_[i];
      break;
    }
  if (!opened || !opened->matched) return finish(PersonalCardState::NotSaved);
  unsigned slot = 0;
  while (slot < totalCount_ && totals_[slot].ordinal != opened->ordinal) ++slot;
  if (slot == totalCount_) {
    if (totalCount_ == totals_.size()) return finish(PersonalCardState::Oversize);
    totals_[totalCount_++].ordinal = opened->ordinal;
  }
  auto& total = totals_[slot];
  total.seconds += seconds;
  if (event.start >= total.last) {
    total.last = event.start;
    total.stopKnown = opened->format == 2 || opened->format == 3;
    total.stop = total.stopKnown ? event.page + 1 : 0;
    total.pages = total.stopKnown ? event.pages : 0;
    total.percent = uint8_t(uint64_t(event.fraction) * 100 / event.scale);
  }
  return true;
}
bool NativeYearAgoWorker::rankSelection() {
  if (rankAt_ == totalCount_) return publishSelection();
  const auto candidate = rankAt_++;
  if (!index_.read({frozen_, totals_[candidate].ordinal}, book_)) return finish(PersonalCardState::Unavailable);
  if (candidate == 0 || totals_[candidate].seconds > totals_[best_].seconds ||
      (totals_[candidate].seconds == totals_[best_].seconds && std::strcmp(book_.path.data(), bestPath_.data()) < 0)) {
    best_ = candidate;
    bestPath_ = book_.path;
  }
  return true;
}
bool NativeYearAgoWorker::publishSelection() {
  const auto& total = totals_[best_];
  if (!index_.summary({frozen_, total.ordinal}, published_.book)) return finish(PersonalCardState::Unavailable);
  published_.status.state = PersonalCardState::Ready;
  published_.status.origin = PersonalOrigin::ThisReader;
  published_.status.total = totalCount_;
  published_.seconds = total.seconds;
  published_.secondsKnown = published_.daysKnown = true;
  published_.days = 1;
  published_.stopKnown = total.stopKnown;
  published_.stop = total.stop;
  published_.pages = total.pages;
  published_.percent = total.percent;
  published_.percentKnown = true;
  published_.year = day_.year;
  published_.month = day_.month;
  published_.day = day_.day;
  stage_ = Stage::Done;
  return true;
}
bool NativeYearAgoWorker::tick() {
  if (!busy()) return true;
  if (!index_.ready() || index_.provenance() != frozen_ || index_.count() != bookCount_)
    return finish(PersonalCardState::Unavailable);
  switch (stage_) {
    case Stage::RecoverPages: {
      const auto result = pages_.readRecoveryStep();
      if (result == storage::JournalResult::Incomplete) return true;
      if (result != storage::JournalResult::Ok)
        return finish(pages_.unsupportedReadVersion() ? PersonalCardState::Unsupported
                                                      : PersonalCardState::Unavailable);
      rows_ = pages_.count();
      stage_ = Stage::RecoverOpens;
      return true;
    }
    case Stage::RecoverOpens:
      if (opens_.recover() != storage::JournalResult::Ok) return finish(PersonalCardState::Unavailable);
      stage_ = Stage::ReadOpens;
      return true;
    case Stage::ReadOpens:
      return readOpen();
    case Stage::ReadIndex: {
      bool all = true;
      for (unsigned i = 0; i < openCount_; ++i) all = all && map_[i].matched;
      if (all || bookAt_ == bookCount_) {
        stage_ = Stage::ReadVisits;
        return true;
      }
      if (!index_.read({frozen_, bookAt_}, book_)) return finish(PersonalCardState::Unavailable);
      bookHash_ = pathHash(book_.path.data());
      joinAt_ = 0;
      stage_ = Stage::Join;
      return true;
    }
    case Stage::Join:
      return joinBook();
    case Stage::ReadVisits:
      return readVisit();
    case Stage::Rank:
      return rankSelection();
    default:
      return true;
  }
}
}  // namespace booksync
