// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class FontAssetScene : uint8_t { List, Loading, Error };
enum class FontAssetAction : uint8_t { Pick, Apply, UseBuiltin, Retry, Page, Back };
struct FontAssetRow {
  std::array<char, 48> name{};
  uint16_t key = 0;
  bool selected = false;
};
struct FontAssetsView {
  uint64_t epoch = 0, revision = 0;
  uint32_t catalog = 0;
  std::array<FontAssetRow, 3> rows{};
  uint16_t page = 0, total = 0;
  uint8_t count = 0, picked = 0, bookFonts = 0;
  FontAssetScene scene = FontAssetScene::List;
  bool open = false;
};
struct FontAssetRequest {
  uint64_t epoch = 0, revision = 0;
  FontAssetAction action = FontAssetAction::Back;
  uint16_t value = 0;
};
static_assert(sizeof(FontAssetsView) <= 192);
}  // namespace booksync
