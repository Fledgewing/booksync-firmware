// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

#include "booksync/interface/HomeLayout.h"
// The card Home shared by X4 Pro and X3 (docs/booksync/x4-redesign.md).
// Pure geometry: no renderer, fonts or Library reads, so it is host tested.
// Cards stack full width; two adjacent stat cards share one row. A card that
// does not fit starts the next screen of the same page.
namespace booksync::homecards {
// Fixed chrome, physical pixels. Every touch target is at least 52 px.
constexpr int StatusPixels = 50;  // time left, battery right, bold 25 px cap
constexpr int TabPixels = 64;     // Home | Library | Settings
constexpr int Margin = 12;
constexpr int Gap = 12;
constexpr int Pad = 16;        // inside every card
constexpr int CardTitle = 48;  // card heading row (bold 25 px text)
constexpr int RowPixels = 56;  // one book or destination row
constexpr int MaxRows = 3;     // rows shown per list card
constexpr int MaxSlots = 8;

enum class Shape : uint8_t { Hero, Stat, Action, List, Menu, Plain };
constexpr Shape cardShape(WidgetKind kind) {
  switch (kind) {
    case WidgetKind::Continue:
      return Shape::Hero;
    case WidgetKind::Week:
    case WidgetKind::Streak:
    case WidgetKind::Year:
    case WidgetKind::Monthly:
    case WidgetKind::Today:
    case WidgetKind::Pages:
    case WidgetKind::Goal:
    case WidgetKind::Forecast:
    case WidgetKind::When:
    case WidgetKind::Records:
    case WidgetKind::Battery:
    case WidgetKind::Clock:
      return Shape::Stat;
    case WidgetKind::Sync:
      return Shape::Action;
    case WidgetKind::Shelf:
    case WidgetKind::Browse:
    case WidgetKind::Lists:
    case WidgetKind::Discover:
    case WidgetKind::Recommended:
      return Shape::List;
    case WidgetKind::Library:
    case WidgetKind::QuickControls:
    case WidgetKind::Light:
      return Shape::Menu;
    default:
      return Shape::Plain;
  }
}
// Menu cards show 2x2 (four) or 1x2 (two) large tiles.
constexpr int menuItems(WidgetKind kind) { return kind == WidgetKind::Light ? 2 : 4; }
// Height depends only on the kind and the number of rows it has to show, so
// a card never changes size between Loading and its real value (no jumps on
// the e-ink panel when data arrives). Lists always reserve MaxRows rows.
constexpr int height(WidgetKind kind) {
  switch (cardShape(kind)) {
    case Shape::Hero:
      return 160;
    case Shape::Stat:
      return 120;
    case Shape::Action:
      return 96;
    case Shape::List:
      return CardTitle + MaxRows * RowPixels + 8;
    case Shape::Menu:
      return CardTitle + (menuItems(kind) / 2) * (64 + 8) + 8;
    default:
      return 112;
  }
}
struct Box {
  int x = 0, y = 0, width = 0, height = 0;
  constexpr bool encloses(int px, int py) const { return px >= x && px < x + width && py >= y && py < y + height; }
};
struct CardSlot {
  Box box;
  uint8_t widget = 0;
};
struct Plan {
  CardSlot slots[MaxSlots]{};
  uint8_t count = 0;
  uint8_t first = 0, next = 0;  // widgets [first, next) are on this screen
};
// Content area between the status bar and the tab bar.
constexpr Box cardsArea(int left, int top, int width, int floor) {
  return Box{left + Margin, top + StatusPixels + Margin, width - 2 * Margin,
             floor - TabPixels - Margin - (top + StatusPixels + Margin)};
}
constexpr Plan plan(const WidgetKind* kinds, uint8_t count, uint8_t first, Box area) {
  Plan planned{};
  planned.first = planned.next = first;
  int y = area.y;
  uint8_t i = first;
  while (i < count && planned.count < MaxSlots) {
    const bool pair = cardShape(kinds[i]) == Shape::Stat && i + 1 < count && cardShape(kinds[i + 1]) == Shape::Stat &&
                      planned.count + 1 < MaxSlots;
    const int h = height(kinds[i]);
    // The first card always shows, clipped to the area, so a page can never
    // be stuck on an empty screen.
    if (planned.count && y + h > area.y + area.height) break;
    const int clipped = y + h > area.y + area.height ? area.y + area.height - y : h;
    if (pair) {
      const int half = (area.width - Gap) / 2;
      planned.slots[planned.count++] = {Box{area.x, y, half, clipped}, i};
      planned.slots[planned.count++] = {Box{area.x + area.width - half, y, half, clipped}, uint8_t(i + 1)};
      i += 2;
    } else {
      planned.slots[planned.count++] = {Box{area.x, y, area.width, clipped}, i};
      ++i;
    }
    y += clipped + Gap;
  }
  planned.next = i;
  return planned;
}
// First widget of the screen before `first` (screens are recomputed from 0).
constexpr uint8_t previousFirst(const WidgetKind* kinds, uint8_t count, uint8_t first, Box area) {
  uint8_t start = 0;
  while (start < first) {
    const auto screen = plan(kinds, count, start, area);
    if (screen.next >= first || screen.next == start) return start;
    start = screen.next;
  }
  return 0;
}
// Touch hit inside a card. -1 is the card's heading (open the whole list);
// 0.. is the row or tile under the finger; -2 misses every target.
constexpr int cardHit(WidgetKind kind, Box card, int px, int py) {
  if (!card.encloses(px, py)) return -2;
  switch (cardShape(kind)) {
    case Shape::List: {
      if (py < card.y + CardTitle) return -1;
      const int row = (py - card.y - CardTitle) / RowPixels;
      return row < MaxRows ? row : -2;
    }
    case Shape::Menu: {
      if (py < card.y + CardTitle) return -2;
      const int row = (py - card.y - CardTitle) / (64 + 8);
      const int col = px < card.x + card.width / 2 ? 0 : 1;
      const int item = row * 2 + col;
      return item < menuItems(kind) ? item : -2;
    }
    default:
      return 0;
  }
}
// Rects of the menu tiles and list rows, shared by painting and hit tests.
constexpr Box menuTile(Box card, int item) {
  const int half = (card.width - 2 * Pad - 8) / 2;
  return Box{card.x + Pad + (item % 2) * (half + 8), card.y + CardTitle + (item / 2) * (64 + 8), half, 64};
}
constexpr Box listRow(Box card, int row) {
  return Box{card.x + Pad, card.y + CardTitle + row * RowPixels, card.width - 2 * Pad, RowPixels};
}
// Tabs: Home (shows the page name; tapping it again turns to the next page,
// such as Stats), Library (the catalog hub) and Settings.
enum class Tab : uint8_t { Home, Library, Settings };
constexpr Tab TabOrder[] = {Tab::Home, Tab::Library, Tab::Settings};
constexpr uint8_t TabCount = sizeof(TabOrder) / sizeof(TabOrder[0]);
constexpr Box tabBox(int left, int width, int floor, uint8_t index, uint8_t count) {
  const int w = width / count;
  return Box{left + index * w, floor - TabPixels, index + 1 == count ? width - index * w : w, TabPixels};
}
}  // namespace booksync::homecards
