#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "HomeUnwind.h"

namespace {
struct Screen {
  bool home;
};
using Stack = std::vector<std::unique_ptr<Screen>>;
Stack stack(std::initializer_list<bool> homes) {
  Stack s;
  for (const bool home : homes) s.push_back(std::make_unique<Screen>(Screen{home}));
  return s;
}
const auto isHome = [](const Screen& screen) { return screen.home; };
}  // namespace

// Home -> Settings -> Device: going Home pops back to the live Home (index 0)
// instead of rebuilding it from SD.
TEST(HomeUnwind, PopsBackToLiveHomeUnderPushedScreens) {
  EXPECT_EQ(HomeUnwind::target(stack({true, false}), isHome, true), 0);
  EXPECT_EQ(HomeUnwind::target(stack({false, true, false}), isHome, true), 1);
}

TEST(HomeUnwind, RebuildsWhenNoHomeIsBelow) {
  EXPECT_EQ(HomeUnwind::target(stack({}), isHome, true), -1);
  EXPECT_EQ(HomeUnwind::target(stack({false, false}), isHome, true), -1);
  Stack withGap = stack({true});
  withGap.push_back(nullptr);
  EXPECT_EQ(HomeUnwind::target(withGap, isHome, true), 0);
}

// A queued navigation keeps its own target; Home is rebuilt after it.
TEST(HomeUnwind, RebuildsWhenNavigationIsQueued) {
  EXPECT_EQ(HomeUnwind::target(stack({true, false}), isHome, false), -1);
}
