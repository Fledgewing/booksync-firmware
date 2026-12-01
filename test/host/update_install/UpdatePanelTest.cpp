#include <gtest/gtest.h>

#include "booksync/ui/updates/Panel.h"
namespace {
using namespace booksync;
class LibraryProbe final : public Library {
 public:
  UpdateView view{};
  UpdateRequest command{UpdateAction::Back, 0};
  unsigned commands = 0;
  bool admit = true;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Accepted; }
  UpdateView updateView() const override { return view; }
  bool updateCommand(UpdateRequest r) override {
    command = r;
    ++commands;
    return admit;
  }
};
TEST(UpdatePanel, OnlyAnAdmittedLibraryCommandLeavesTheSettingsMenu) {
  LibraryProbe l;
  l.view.revision = 17;
  UpdatesPanel p(l);
  p.enterUpdates();
  ASSERT_TRUE(p.updateMenu());
  l.admit = false;
  EXPECT_EQ(p.activateUpdate(0), UpdateRoute::None);
  EXPECT_TRUE(p.updateMenu());
  EXPECT_EQ(l.command.revision, 17u);
  EXPECT_EQ(l.command.action, UpdateAction::Check);
  l.admit = true;
  p.activateUpdate(0);
  EXPECT_FALSE(p.updateMenu());
}
TEST(UpdatePanel, DestructiveProgressOffersNoActionAndIgnoresBack) {
  for (auto s : {UpdateScreen::Install, UpdateScreen::Restart, UpdateScreen::RollbackProgress}) {
    LibraryProbe l;
    l.view.revision = 1;
    l.view.screen = s;
    l.view.canLeave = false;
    UpdatesPanel p(l);
    p.enterUpdates();
    EXPECT_EQ(p.updateChoices(), 0);
    EXPECT_EQ(p.backUpdate(), UpdateRoute::None);
    p.activateUpdate(0);
    EXPECT_EQ(l.commands, 0u);
  }
}
TEST(UpdatePanel, ChildRoutesDoNotInventAServiceResultOrStartAWrite) {
  LibraryProbe l;
  l.view.revision = 1;
  l.view.screen = UpdateScreen::Space;
  UpdatesPanel p(l);
  p.enterUpdates();
  EXPECT_EQ(p.activateUpdate(0), UpdateRoute::StoragePage);
  EXPECT_EQ(l.commands, 0u);
  l.view.screen = UpdateScreen::Layout;
  ++l.view.revision;
  p.pollUpdates();
  EXPECT_EQ(p.activateUpdate(1), UpdateRoute::Details);
  EXPECT_EQ(l.commands, 0u);
  l.view.screen = UpdateScreen::Success;
  ++l.view.revision;
  p.pollUpdates();
  EXPECT_EQ(p.activateUpdate(1), UpdateRoute::News);
  EXPECT_EQ(l.commands, 0u);
}
TEST(UpdatePanel, ConfirmDefaultsToLaterAndReturnDefaultsToStay) {
  LibraryProbe l;
  l.view.revision = 3;
  l.view.screen = UpdateScreen::Confirm;
  UpdatesPanel p(l);
  p.enterUpdates();
  p.activateUpdate(0);
  EXPECT_EQ(l.command.action, UpdateAction::Later);
  p.activateUpdate(1);
  EXPECT_EQ(l.command.action, UpdateAction::Confirm);
  l.view.screen = UpdateScreen::Rollback;
  ++l.view.revision;
  p.pollUpdates();
  p.activateUpdate(0);
  EXPECT_EQ(l.command.action, UpdateAction::Back);
}
TEST(UpdatePanel, AnUncertainWriteCannotReopenCheckOrInstall) {
  LibraryProbe l;
  l.view.revision = 9;
  l.view.canCheck = false;
  UpdatesPanel p(l);
  p.enterUpdates();
  EXPECT_FALSE(p.updateMenu());
  EXPECT_EQ(p.activateUpdate(0), UpdateRoute::Close);
  EXPECT_EQ(l.commands, 0u);
}
}  // namespace
