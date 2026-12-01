#pragma once

#include <EpdFontFamily.h>
#include <array>

enum class Color { Black };
class GfxRenderer {
 public:
  void fillRoundedRect(int, int, int, int, int, Color) const {}
  struct Rounded { int x, y, width, height, stroke, radius; bool black; };
  mutable std::array<Rounded, 4> rounded{};
  mutable unsigned roundedCount = 0;
  void drawRoundedRect(int x, int y, int width, int height, int stroke, int radius, bool black) const {
    if (roundedCount < rounded.size()) rounded[roundedCount++] = {x, y, width, height, stroke, radius, black};
  }
  void beginTextClip(int, int, int, int) const {}
  void endTextClip() const {}
  int getLineHeight(int) const { return 20; }
  int getTextWidth(int, const char*, EpdFontFamily::Style) const { return 0; }
  void fillRect(int, int, int, int, bool) const {}
  void drawRect(int, int, int, int, bool) const {}
  void drawText(int, int, int, const char*, bool, EpdFontFamily::Style) const {}
};
