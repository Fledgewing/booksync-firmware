// SPDX-License-Identifier: GPL-3.0-or-later
#include "Achievements.h"

#include <cmath>
#include <cstring>
#include <ctime>

#include "booksync/services/Clock.h"
namespace booksync {
namespace {
// Keep the timezone conversion frame separate from the summary projection.
__attribute__((noinline)) bool savedAwardDate(const char* text, ClockStatus clock, AchievementWidget& out) {
  const auto checked = projectClock(clock.evidence, clock.utcSeconds, clock.local);
  if (!checked.hasDateTime() || checked.utcOffsetSeconds != clock.utcOffsetSeconds) return false;
  const auto n = std::strlen(text);
  if (n < 20 || n > 40) return false;
  auto digits = [&](unsigned at, unsigned count) -> int {
    int value = 0;
    while (count--) {
      auto c = text[at++];
      if (c < '0' || c > '9') return -1;
      value = value * 10 + c - '0';
    }
    return value;
  };
  const int year = digits(0, 4), month = digits(5, 2), day = digits(8, 2), hour = digits(11, 2), minute = digits(14, 2),
            second = digits(17, 2);
  if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' || text[16] != ':' || year < 1970 ||
      year > 9998 || month < 1 || month > 12 || day < 1 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
      second < 0 || second > 59)
    return false;
  static constexpr uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (day > lengths[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) return false;
  size_t at = 19;
  if (at < n && text[at] == '.') {
    ++at;
    const auto begin = at;
    while (at < n && text[at] >= '0' && text[at] <= '9') ++at;
    if (at == begin) return false;
  }
  int offset = 0;
  if (at + 1 == n && text[at] == 'Z') {
  } else if (at + 6 == n && (text[at] == '+' || text[at] == '-') && text[at + 3] == ':') {
    const int hours = digits(at + 1, 2), minutes = digits(at + 4, 2);
    if (hours < 0 || hours > 18 || minutes < 0 || minutes > 59 || (hours == 18 && minutes)) return false;
    offset = (hours * 3600 + minutes * 60) * (text[at] == '-' ? -1 : 1);
  } else
    return false;
  const int adjusted = year - (month <= 2), era = adjusted / 400;
  const unsigned y = adjusted - era * 400, m = month > 2 ? month - 3 : month + 9;
  const int64_t days = era * 146097LL + y * 365 + y / 4 - y / 100 + (153 * m + 2) / 5 + day - 1 - 719468;
  const time_t stamp = time_t(days * 86400 + hour * 3600 + minute * 60 + second - offset),
               now = time_t(clock.utcSeconds);
  tm mapped{};
  if (!localtime_r(&now, &mapped) || mapped.tm_year + 1900 != clock.local.year ||
      mapped.tm_mon + 1 != clock.local.month || mapped.tm_mday != clock.local.day ||
      mapped.tm_hour != clock.local.hour || mapped.tm_min != clock.local.minute)
    return false;
  if (!localtime_r(&stamp, &mapped) || mapped.tm_year + 1900 < 1970 || mapped.tm_year + 1900 > 9998) return false;
  out.year = mapped.tm_year + 1900;
  out.month = mapped.tm_mon + 1;
  out.day = mapped.tm_mday;
  return true;
}
}  // namespace
void projectAchievements(const AchievementSummary& source, DeliveryTicket account, ClockStatus clock, bool stale,
                         AchievementWidget& out) {
  const auto validatedClock = projectClock(clock.evidence, clock.utcSeconds, clock.local);
  if (!validatedClock.hasDateTime() || validatedClock.utcOffsetSeconds != clock.utcOffsetSeconds) clock = {};
  out.clear();
  if (!account.owner || !account.epoch) return;
  switch (source.availability) {
    case AchievementAvailability::Ready:
      out.status.state = TimeCardState::Ready;
      break;
    case AchievementAvailability::Empty:
      out.status.state = TimeCardState::Empty;
      return;
    case AchievementAvailability::Off:
      out.status.state = TimeCardState::Off;
      return;
    case AchievementAvailability::Unsupported:
      out.status.state = TimeCardState::Unsupported;
      return;
    case AchievementAvailability::Unavailable:
      out.status.state = TimeCardState::Unavailable;
      return;
    case AchievementAvailability::Oversize:
      out.status.state = TimeCardState::Oversize;
      return;
    default:
      return;
  }
  if (source.earned > source.total || source.total > 1000000000000ULL || source.latest.back() || source.next.back() ||
      source.awardedAt.back() || source.unit.back() ||
      (source.progressKnown &&
       (!std::isfinite(source.progress) || !std::isfinite(source.threshold) || source.threshold <= 0 ||
        source.threshold > 1e12 || source.progress < 0 || source.progress > source.threshold))) {
    out.status.state = TimeCardState::Unavailable;
    return;
  }
  out.account = account;
  out.earned = source.earned;
  out.total = source.total;
  out.latest = source.latest;
  out.next = source.next;
  out.progressKnown = source.progressKnown;
  out.progress = source.progress;
  out.threshold = source.threshold;
  if (!std::strcmp(source.unit.data(), "days"))
    out.unit = AchievementUnit::Days;
  else if (!std::strcmp(source.unit.data(), "pages"))
    out.unit = AchievementUnit::Pages;
  else if (!std::strcmp(source.unit.data(), "books"))
    out.unit = AchievementUnit::Books;
  out.dateKnown = savedAwardDate(source.awardedAt.data(), clock, out);
  out.status.stale = stale;
  if (clock.hasDateTime() && source.snapshotAt && clock.utcSeconds >= 0 &&
      uint64_t(clock.utcSeconds) >= source.snapshotAt) {
    out.ageKnown = true;
    out.status.ageDays = (uint64_t(clock.utcSeconds) - source.snapshotAt) / 86400;
  }
}
}  // namespace booksync
