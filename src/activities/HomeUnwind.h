#pragma once

// goHome() replaces the whole stack with a new Home. Rebuilding Home
// reloads the local library index, the widget data and the cover artwork from
// SD, which costs seconds per switch. When Home is still alive under pushed
// screens (Settings and its subpages), popping back to it is the same visible
// result without any of that work (ActivityManager::returnHome).
namespace HomeUnwind {

// Stack position of the live Home to pop back to, or -1 when Home must be
// rebuilt: another navigation is already queued or no Home sits below the
// current screen.
template <class Stack, class IsHome>
int target(const Stack& stack, IsHome isHome, bool navigationIdle) {
  if (!navigationIdle) return -1;
  for (int i = static_cast<int>(stack.size()) - 1; i >= 0; --i)
    if (stack[i] && isHome(*stack[i])) return i;
  return -1;
}

}  // namespace HomeUnwind
