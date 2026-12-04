// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
// Feed logical HAL samples, including the last held point on release. GT911
// polls at 8 ms; foreground samples may arrive less often during rendering.
class HomeGesture {
 public:
  enum class Action { None, Previous, Next, Settings, Up, Down };
  Action trackHomeContact(bool down, bool held, bool released, bool multiple, int x, int y, uint32_t tickMs, int height,
                          int target) {
    if (multiple) {
      active_ = false;
      return Action::None;
    }
    if (down) {
      active_ = true;
      sx_ = ex_ = x;
      sy_ = ey_ = y;
      began_ = tickMs;
    }
    if (active_ && held) {
      ex_ = x;
      ey_ = y;
    }
    if (!released || !active_) return Action::None;
    active_ = false;
    if (tickMs - began_ > 1800) return Action::None;
    const int dx = ex_ - sx_, dy = ey_ - sy_;
    const int threshold = target * 3 / 4;
    if (gestureMagnitude(dy) >= threshold && gestureMagnitude(dy) * 2 >= gestureMagnitude(dx) * 3) {
      if (dy < 0 && sy_ >= height - target) return Action::Settings;
      return dy < 0 ? Action::Up : Action::Down;
    }
    if (gestureMagnitude(dx) >= threshold && gestureMagnitude(dx) * 2 >= gestureMagnitude(dy) * 3)
      return dx < 0 ? Action::Next : Action::Previous;
    return Action::None;
  }

 private:
  static constexpr int gestureMagnitude(int value) { return value < 0 ? -value : value; }
  int sx_ = 0, sy_ = 0, ex_ = 0, ey_ = 0;
  uint32_t began_ = 0;
  bool active_ = false;
};
}  // namespace booksync
