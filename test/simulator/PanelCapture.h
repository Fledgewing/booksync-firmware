// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL.h>

#include <array>
#include <cstdio>
#include <cstdlib>

#include "activities/Activity.h"
// Use the same real SDL HAL panel readback as PR #117's Library cover checks.
// Never mistake the restored BW working framebuffer for the gray display.
namespace panelCapture {
inline void write(FILE* file, GfxRenderer& renderer) {
  display.presentIfNeeded();
  // Settle queued SDL resize events before asserting 1:1 panel readback.
  SDL_PumpEvents();
  SDL_Renderer* output = nullptr;
  for (uint32_t id = 1; id < 32; ++id)
    if (auto* window = SDL_GetWindowFromID(id))
      if (auto* candidate = SDL_GetRenderer(window)) output = candidate;
  int width = 0, height = 0;
  const int fullWidth = renderer.getScreenWidth(), fullHeight = renderer.getScreenHeight();
  if (!output || SDL_GetRendererOutputSize(output, &width, &height) || width != fullWidth - 4 ||
      height != fullHeight - 4 || width > 1024) {
    LOG_ERR("BSW", "Native 1x SDL panel readback unavailable: output=%dx%d expected=%dx%d", width, height, fullWidth - 4, fullHeight - 4);
    std::fflush(nullptr);
    std::_Exit(140);
  }
  // Host-only one-row readback scratch; never built into device firmware.
  static std::array<uint32_t, 1024> row{};
  std::fprintf(file, "P5\n%d %d\n255\n", fullWidth, fullHeight);
  for (int y = 0; y < fullHeight; ++y) {
    if (y >= 2 && y < fullHeight - 2) {
      SDL_Rect rect{0, y - 2, width, 1};
      if (SDL_RenderReadPixels(output, &rect, SDL_PIXELFORMAT_ARGB8888, row.data(), width * 4)) std::_Exit(141);
    }
    for (int x = 0; x < fullWidth; ++x)
      std::fputc(x < 2 || x >= fullWidth - 2 || y < 2 || y >= fullHeight - 2 ? 255 : row[x - 2] & 255, file);
  }
}
}  // namespace panelCapture
