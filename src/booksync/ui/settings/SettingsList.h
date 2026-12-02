// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
// Shared compact settings-list rhythm. Callers use the same row bounds for
// drawing and hit testing; capacity reserves actions and the safe footer first.
struct SettingsListPage {
  static constexpr int RowPixels = 32;
  static uint8_t fitSettingsRows(int listTop, int listEnd, int listStride, uint8_t limit) {
    const int available = listStride > 0 ? (listEnd - listTop) / listStride : 0;
    return available < 1 ? 1 : available > limit ? limit : uint8_t(available);
  }
  static uint8_t pages(uint8_t count, uint8_t capacity) { return count ? (count + capacity - 1) / capacity : 1; }
};
}  // namespace booksync
