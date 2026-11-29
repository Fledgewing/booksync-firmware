// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/interface/HomeLayout.h"
#include "booksync/ui/EditorAddRemove.h"
namespace {
using namespace booksync;
class ProfileLibrary final : public Library {
 public:
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  HomePage homePage() const override {
    HomePage p;
    p.revision = 1;
    p.textOnly = BOOKSYNC_WIDGET_C3;
    return p;
  }
};
TEST(WidgetProfile, RegistryAdmitsOnlyCompiledKinds) {
  unsigned count = 0;
  for (unsigned k = 0; k < unsigned(WidgetKind::Count); ++k) count += widgetBuilt(WidgetKind(k));
#if BOOKSYNC_WIDGET_C3
  EXPECT_EQ(count, 3u);
  EXPECT_TRUE(widgetBuilt(WidgetKind::Continue));
  EXPECT_TRUE(widgetBuilt(WidgetKind::Shelf));
  EXPECT_TRUE(widgetBuilt(WidgetKind::Browse));
#else
  EXPECT_EQ(count, unsigned(WidgetKind::Count));
#endif
  EXPECT_FALSE(widgetBuilt(WidgetKind::Count));
}
TEST(WidgetProfile, EditorNeverOffersAnExcludedKindOrDuplicate) {
  ProfileLibrary library;
  EditorAddRemove editor(library, false);
  editor.enter();
  editor.chooseEditor(0);
  EXPECT_EQ(editor.editorAddKind(0), WidgetKind::Continue);
  EXPECT_EQ(editor.editorAddKind(1), WidgetKind::Shelf);
  EXPECT_EQ(editor.editorAddKind(2), BOOKSYNC_WIDGET_C3 ? WidgetKind::Browse : WidgetKind::Library);
  uint64_t seen = 0;
  for (unsigned i = 0; i < editor.rows(); ++i) {
    auto kind = editor.editorAddKind(i);
    EXPECT_TRUE(widgetBuilt(kind));
    auto bit = uint64_t(1) << unsigned(kind);
    EXPECT_EQ(seen & bit, 0u);
    seen |= bit;
  }
#if BOOKSYNC_WIDGET_C3
  EXPECT_EQ(editor.rows(), 3);
#endif
}
}  // namespace
