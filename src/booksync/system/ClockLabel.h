// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <cstddef>
#include "booksync/interface/Clock.h"
namespace booksync {
// Header and widgets share the worker-published civil time. Never fall back to
// a separate RTC in UI code after the worker has synchronized system UTC.
inline bool clockLabel(ClockStatus value, char* out, size_t size, bool twelve) {
  if (!out || !size) return false;
  out[0] = 0;
  if (!value.hasDateTime()) return false;
  if (twelve)
    std::snprintf(out, size, "%u:%02u %s", value.local.hour % 12 ? value.local.hour % 12 : 12,
                  value.local.minute, value.local.hour < 12 ? "AM" : "PM");
  else
    std::snprintf(out, size, "%02u:%02u", value.local.hour, value.local.minute);
  return true;
}
}
