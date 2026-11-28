// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class RouteCardState : uint8_t { NotSaved, Ready, Empty, Off, Unsupported, Unavailable, Oversize };
struct NextStopWidget {
  std::array<char, 96> current{}, next{};
  uint64_t revision = 0;
  uint32_t nextSeconds = 0, endSeconds = 0, ageDays = 0;
  uint16_t chapter = 0, remaining = 0, bytes = sizeof(NextStopWidget);
  RouteCardState state = RouteCardState::NotSaved;
  bool nextKnown = false, endKnown = false, stale = false, ageKnown = false;
  void clear() {
    current.fill(0);
    next.fill(0);
    revision = nextSeconds = endSeconds = ageDays = chapter = remaining = 0;
    bytes = sizeof(NextStopWidget);
    state = RouteCardState::NotSaved;
    nextKnown = endKnown = stale = ageKnown = false;
  }
};
static_assert(sizeof(NextStopWidget) <= 256);
}  // namespace booksync
