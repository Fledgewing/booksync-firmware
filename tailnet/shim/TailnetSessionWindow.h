// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace tailnet {
// One window covers control, peer discovery and WireGuard, including retries.
// Unsigned subtraction also works across the millisecond clock wrapping.
constexpr uint32_t SessionWindowMs = 30000;
constexpr uint32_t remaining(uint32_t started, uint32_t now, uint32_t limit = SessionWindowMs) {
  const uint32_t elapsed = now - started;
  return elapsed < limit ? limit - elapsed : 0;
}
}  // namespace tailnet
