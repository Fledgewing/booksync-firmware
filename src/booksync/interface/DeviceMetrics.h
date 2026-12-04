// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
// 0.11 LibrarySettingsActivity: 44px rows, zero gap on every profile.
// BookOrbitHomeLayout uses 12px padding and an 8px card gap.
struct DeviceMetrics {
  static constexpr int target(bool) { return 44; }
  static constexpr int padding = 12;
  static constexpr int gap = 8;
};
}  // namespace booksync
