// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <string_view>
namespace booksync::server {
// Strict server UTC clock, in milliseconds. Unknown/offset/malformed clocks
// cannot authorize skipping older pages. No device wall clock is substituted.
inline bool catalogClock(std::string_view text, uint64_t& out) {
  if (text.size() != 20 && text.size() != 24) return false;
  if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' || text[16] != ':' || text.back() != 'Z')
    return false;
  auto number = [&](size_t at, size_t n) {
    unsigned v = 0;
    for (size_t i = 0; i < n; ++i) {
      const char c = text[at + i];
      if (c < '0' || c > '9') return -1;
      v = v * 10 + unsigned(c - '0');
    }
    return int(v);
  };
  const int year = number(0, 4), month = number(5, 2), day = number(8, 2), hour = number(11, 2), minute = number(14, 2),
            second = number(17, 2);
  const int ms = text.size() == 24 ? (text[19] == '.' ? number(20, 3) : -1) : 0;
  if (year < 1970 || month < 1 || month > 12 || day < 1 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
      second < 0 || second > 59 || ms < 0)
    return false;
  constexpr unsigned days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  if (unsigned(day) > days[month - 1] + unsigned(month == 2 && leap)) return false;
  const int y = year - (month <= 2), era = y / 400, yo = y - era * 400;
  const int shifted = month + (month > 2 ? -3 : 9);
  const int doy = (153 * shifted + 2) / 5 + day - 1, doe = yo * 365 + yo / 4 - yo / 100 + doy;
  const int64_t epochDays = int64_t(era) * 146097 + doe - 719468;
  if (epochDays < 0) return false;
  out = ((uint64_t(epochDays) * 24 + hour) * 60 + minute) * 60000 + uint64_t(second) * 1000 + unsigned(ms);
  return true;
}
}  // namespace booksync::server
