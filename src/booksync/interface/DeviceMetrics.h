// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
// SDK BoardConfig: X4 family 800x480, X3 792x528. The pinned SDK
// omits diagonal metadata; product diagonals are 4.3 and 3.7 inches.
// ceil(hypot(width,height) / diagonal * 9 / 25.4): 77 and 92 px.
struct DeviceMetrics {
  static constexpr int target(bool x3) { return x3 ? 92 : 77; }
};
}  // namespace booksync
