#include <gtest/gtest.h>

#include "booksync/services/FontAssets.h"
using namespace booksync;
namespace {
struct Ports {
  unsigned writes = 0;
  uint16_t key = 99;
  bool good = true;
  FontAssetPorts ports() {
    return {this,
            [](void*, uint16_t p, FontAssetsView& v) {
              v.catalog = 42;
              v.total = 5;
              v.count = p ? 2 : 3;
              for (unsigned i = 0; i < v.count; ++i) v.rows[i].key = p * 3 + i;
              return true;
            },
            [](void* c, uint16_t k, uint32_t revision) {
              auto& s = *static_cast<Ports*>(c);
              ++s.writes;
              s.key = k;
              return s.good && revision == 42;
            }};
  }
};
CommandStatus send(FontAssets& s, FontAssetAction a, uint16_t value = 0) {
  auto v = s.fontView();
  return s.submitFonts({v.epoch, v.revision, a, value});
}
}  // namespace
TEST(FontAssets, DeferredLoadCancelAndRetry) {
  FontAssets s;
  Ports p;
  s.enterFonts(p.ports());
  send(s, FontAssetAction::Pick, 2);
  send(s, FontAssetAction::Apply);
  EXPECT_EQ(p.writes, 0u);
  send(s, FontAssetAction::Back);
  s.workFonts(p.ports());
  EXPECT_EQ(p.writes, 0u);
}
TEST(FontAssets, ErrorFallbackAndSuccessfulSelection) {
  FontAssets s;
  Ports p;
  s.enterFonts(p.ports());
  send(s, FontAssetAction::Pick, 2);
  send(s, FontAssetAction::Apply);
  p.good = false;
  s.workFonts(p.ports());
  EXPECT_EQ(s.fontView().scene, FontAssetScene::Error);
  send(s, FontAssetAction::UseBuiltin);
  p.good = true;
  s.workFonts(p.ports());
  EXPECT_EQ(p.key, 0);
  EXPECT_EQ(s.fontView().scene, FontAssetScene::List);
}
TEST(FontAssets, BoundedWindowAndEpoch) {
  FontAssets s;
  Ports p;
  s.enterFonts(p.ports());
  auto old = s.fontView();
  EXPECT_NE(send(s, FontAssetAction::Pick, 3), CommandStatus::Accepted);
  send(s, FontAssetAction::Page, 1);
  s.workFonts(p.ports());
  EXPECT_EQ(s.fontView().rows[0].key, 3);
  EXPECT_NE(send(s, FontAssetAction::Page, 2), CommandStatus::Accepted);
  s.retireFonts(old.epoch);
  s.enterFonts(p.ports());
  EXPECT_NE(s.submitFonts({old.epoch, old.revision, FontAssetAction::Apply}), CommandStatus::Accepted);
}
