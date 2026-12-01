#include <gtest/gtest.h>

#include "booksync/storage/SettingsGeneration.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
void seed() {
  card = {};
  card.oneReader = true;
  card.files["/.booksync/home-layout.json"] = "custom widgets and options";
  card.files["/.booksync/reminders"] = "custom reminders";
  card.files["/.crosspoint/settings.json"] = "native reading/device/PIN";
  card.files["/.booksync/queue-original.journal"] = "unsent";
  card.files["/.booksync/upgrade-original"] = "original upgrade records";
  card.files["/saved.txt"] = "reading";
  card.files["/credentials-and-pairing"] = "preserved";
  card.disk = card.files;
}
void preserved() {
  EXPECT_EQ(card.files.at("/.booksync/home-layout.json"), "custom widgets and options");
  EXPECT_EQ(card.files.at("/.booksync/reminders"), "custom reminders");
  EXPECT_EQ(card.files.at("/.crosspoint/settings.json"), "native reading/device/PIN");
  EXPECT_EQ(card.files.at("/.booksync/queue-original.journal"), "unsent");
  EXPECT_EQ(card.files.at("/.booksync/upgrade-original"), "original upgrade records");
  EXPECT_EQ(card.files.at("/saved.txt"), "reading");
  EXPECT_EQ(card.files.at("/credentials-and-pairing"), "preserved");
}
void coherent(SettingsGeneration& settings) {
  PublishPaths layout{}, reminders{};
  ASSERT_TRUE(settings.paths(SettingsFile::Layout, layout));
  ASSERT_TRUE(settings.paths(SettingsFile::Reminders, reminders));
  EXPECT_EQ(Storage.exists(layout.current), settings.generation() == 0);
  EXPECT_EQ(Storage.exists(reminders.current), settings.generation() == 0);
  EXPECT_LE(settings.generation(), 1u);
  preserved();
}
}  // namespace
TEST(SettingsGenerationTest, OneSelectorSwitchesBothStoresAndPreservesAllOriginals) {
  seed();
  SettingsGeneration settings;
  PublishPaths layout{}, reminders{};
  ASSERT_TRUE(settings.paths(SettingsFile::Layout, layout));
  ASSERT_TRUE(settings.paths(SettingsFile::Reminders, reminders));
  EXPECT_STREQ(layout.current, "/.booksync/home-layout.json");
  ASSERT_EQ(settings.reset(), SettingsResetState::Done);
  coherent(settings);
  card.restart();
  SettingsGeneration reboot;
  coherent(reboot);
  EXPECT_EQ(reboot.generation(), 1u);
  EXPECT_EQ(card.handles, 0);
}
TEST(SettingsGenerationTest, EveryIoFailureEitherKeepsOldSettingsOrConfirmsWholeReset) {
  seed();
  SettingsGeneration baseline;
  ASSERT_EQ(baseline.reset(), SettingsResetState::Done);
  const auto events = card.events.size();
  for (size_t fault = 0; fault < events; ++fault) {
    SCOPED_TRACE(fault);
    seed();
    SettingsGeneration settings;
    card.fail = int(fault);
    auto result = settings.reset();
    if (result == SettingsResetState::Pending) {
      EXPECT_EQ(settings.generation(), 0u);
      result = settings.reset();  // Single transient fault has now passed.
    }
    ASSERT_NE(result, SettingsResetState::Pending);
    const auto expected = result == SettingsResetState::Done ? 1u : 0u;
    EXPECT_EQ(settings.generation(), expected);
    card.restart();
    SettingsGeneration reboot;
    coherent(reboot);
    EXPECT_EQ(reboot.generation(), expected);  // Failed must not become Done on restart.
    EXPECT_EQ(card.handles, 0);
  }
}
TEST(SettingsGenerationTest, EveryPowerCutSelectsOneWholeGenerationOnRestart) {
  seed();
  SettingsGeneration baseline;
  ASSERT_EQ(baseline.reset(), SettingsResetState::Done);
  const auto events = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < events; ++cut) {
      SCOPED_TRACE(cut);
      seed();
      card.eager = eager;
      card.stop = int(cut);
      try {
        SettingsGeneration settings;
        settings.reset();
      } catch (const PowerCut&) {
      }
      card.restart();
      SettingsGeneration reboot;
      coherent(reboot);
      EXPECT_EQ(card.handles, 0);
    }
}
TEST(SettingsGenerationTest, ReadOnlyAndFullCardLeavePreviousSettingsActive) {
  for (bool full : {false, true}) {
    seed();
    card.full = full;
    card.readOnly = !full;
    SettingsGeneration settings;
    EXPECT_EQ(settings.reset(), SettingsResetState::Failed);
    EXPECT_EQ(settings.generation(), 0u);
    coherent(settings);
  }
}
TEST(SettingsGenerationTest, ExistingAbandonedGenerationIsNeverReused) {
  seed();
  card.files["/.booksync/settings-00000001-reminders"] = "abandoned";
  card.disk = card.files;
  SettingsGeneration settings;
  ASSERT_EQ(settings.reset(), SettingsResetState::Done);
  EXPECT_EQ(settings.generation(), 2u);
  EXPECT_EQ(card.files.at("/.booksync/settings-00000001-reminders"), "abandoned");
  preserved();
}

TEST(SettingsGenerationTest, UnknownSelectorIsNeverReplacedByReset) {
  seed();
  card.files["/.booksync/settings-generation"] = "future format";
  card.disk = card.files;
  const auto previous = card.files;
  SettingsGeneration settings;
  EXPECT_EQ(settings.reset(), SettingsResetState::Failed);
  EXPECT_EQ(card.files, previous);
}

TEST(SettingsGenerationTest, RepeatResetFailuresNeverActivateHalfOrFailedGeneration) {
  seed();
  SettingsGeneration initial;
  ASSERT_EQ(initial.reset(), SettingsResetState::Done);
  PublishPaths paths{};
  ASSERT_TRUE(initial.paths(SettingsFile::Layout, paths));
  card.files[paths.current] = "new custom layout";
  ASSERT_TRUE(initial.paths(SettingsFile::Reminders, paths));
  card.files[paths.current] = "new custom reminders";
  card.disk = card.files;
  const auto saved = card.files;
  card.events.clear();
  ASSERT_EQ(initial.reset(), SettingsResetState::Done);
  const auto count = card.events.size();
  for (size_t fault = 0; fault < count; ++fault) {
    SCOPED_TRACE(fault);
    card = {};
    card.files = card.disk = saved;
    card.oneReader = true;
    SettingsGeneration attempt;
    ASSERT_TRUE(attempt.paths(SettingsFile::Layout, paths));
    card.events.clear();
    card.fail = int(fault);
    auto result = attempt.reset();
    if (result == SettingsResetState::Pending) {
      EXPECT_EQ(attempt.generation(), 1u);
      result = attempt.reset();
    }
    ASSERT_NE(result, SettingsResetState::Pending);
    const auto expected = result == SettingsResetState::Done ? 2u : 1u;
    card.restart();
    SettingsGeneration reboot;
    ASSERT_TRUE(reboot.paths(SettingsFile::Layout, paths));
    EXPECT_EQ(reboot.generation(), expected);
    EXPECT_EQ(Storage.exists(paths.current), expected == 1);
    ASSERT_TRUE(reboot.paths(SettingsFile::Reminders, paths));
    EXPECT_EQ(Storage.exists(paths.current), expected == 1);
    for (const auto& pair : saved) {
      if (pair.first.find("settings-generation") == std::string::npos)
        EXPECT_EQ(card.files.at(pair.first), pair.second);
    }
  }
}

TEST(SettingsGenerationTest, CardLossDuringUncertainCommitNeverBecomesFalseFailure) {
  seed();
  SettingsGeneration baseline;
  ASSERT_EQ(baseline.reset(), SettingsResetState::Done);
  const auto count = card.events.size();
  unsigned pendingCases = 0;
  for (size_t fault = 0; fault < count; ++fault) {
    seed();
    SettingsGeneration settings;
    card.readOnlyAt = int(fault);
    auto result = settings.reset();
    if (result != SettingsResetState::Pending) continue;
    ++pendingCases;
    EXPECT_EQ(settings.generation(), 0u);
    card.present = false;
    EXPECT_EQ(settings.reset(), SettingsResetState::Pending);
    EXPECT_EQ(settings.generation(), 0u);
    card.present = true;
    card.readOnly = false;
    card.readOnlyAt = -1;
    ASSERT_EQ(settings.reset(), SettingsResetState::Done);
    card.restart();
    SettingsGeneration reboot;
    coherent(reboot);
    EXPECT_EQ(reboot.generation(), 1u);
  }
  EXPECT_GT(pendingCases, 0u);
}
