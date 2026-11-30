// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Commands.h"
#include "booksync/interface/FontAssets.h"
namespace booksync {
struct FontAssetPorts {
  void* context = nullptr;
  bool (*catalog)(void*, uint16_t, FontAssetsView&) = nullptr;
  bool (*apply)(void*, uint16_t, uint32_t) = nullptr;
};
class FontAssets {
 public:
  bool enterFonts(FontAssetPorts);
  FontAssetsView fontView() const { return view_; }
  CommandStatus submitFonts(FontAssetRequest);
  bool workFonts(FontAssetPorts);
  void retireFonts(uint64_t);

 private:
  FontAssetsView view_{};
  uint64_t sequence_ = 0;
  uint16_t wanted_ = 0;
  bool queued_ = false;
};
static_assert(sizeof(FontAssets) <= 216);
}  // namespace booksync
