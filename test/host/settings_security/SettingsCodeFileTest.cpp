#include <gtest/gtest.h>

#include "booksync/system/SettingsSecurityRuntime.cpp"
using namespace booksync;
namespace {
struct SettingsCodeFile : testing::Test {
  void SetUp() override {
    card = {};
    card.eager = true;
    card.oneReader = true;
    legacyBlob.clear();
    migrationMarker = 0;
    failCommit = false;
    authorized = false;
  }
  void reboot() {
    card.restart();
    authorized = false;
    refreshSettingsSecurity();
  }
  void seedLegacy() {
    PinRecord old{};
    for (unsigned i = 0; i < sizeof(old.salt); ++i) old.salt[i] = uint8_t(i + 1);
    ASSERT_TRUE(hashPin(old, {1, 2, 3, 4}, old.hash));
    legacyBlob.assign(reinterpret_cast<const char*>(&old), sizeof(old));
  }
};
TEST_F(SettingsCodeFile, MissingFileOnNextBootMeansNoCodeAndOtherFilesStay) {
  card.files["/settings.bin"] = "other settings";
  card.files["/Books/book.epub"] = "book and progress";
  card.files["/sign-ins"] = "login";
  Storage.syncFilesystem();
  refreshSettingsSecurity();
  ASSERT_FALSE(settingsSecurityLocked());
  ASSERT_TRUE(storePin(nullptr, {1, 2, 3, 4}));
  reboot();
  ASSERT_TRUE(settingsSecurityLocked());
  ASSERT_TRUE(Storage.remove(codePath));
  ASSERT_TRUE(Storage.syncFilesystem());
  reboot();
  EXPECT_FALSE(settingsSecurityLocked());
  EXPECT_EQ(card.files.at("/settings.bin"), "other settings");
  EXPECT_EQ(card.files.at("/Books/book.epub"), "book and progress");
  EXPECT_EQ(card.files.at("/sign-ins"), "login");
}
TEST_F(SettingsCodeFile, LegacyMigrationPreservesCodeAndDeletionNeverResurrectsIt) {
  seedLegacy();
  refreshSettingsSecurity();
  EXPECT_EQ(migrationMarker, 1);
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_TRUE(verifyPin(nullptr, {1, 2, 3, 4}));
  EXPECT_FALSE(verifyPin(nullptr, {4, 3, 2, 1}));
  EXPECT_FALSE(legacyBlob.empty());  // even retained legacy bytes cannot resurrect it
  ASSERT_TRUE(Storage.remove(codePath));
  ASSERT_TRUE(Storage.syncFilesystem());
  reboot();
  EXPECT_FALSE(settingsSecurityLocked());
  EXPECT_EQ(card.maxReaders, 1);
}
TEST_F(SettingsCodeFile, CorruptTruncatedOversizedAndSameLengthRecordsAlwaysLock) {
  refreshSettingsSecurity();
  ASSERT_TRUE(storePin(nullptr, {1, 2, 3, 4}));
  const auto good = card.files.at(codePath);
  for (const auto& bad : {std::string(), std::string("bad"), good + "x"}) {
    card.files[codePath] = bad;
    Storage.syncFilesystem();
    reboot();
    EXPECT_TRUE(settingsSecurityLocked());
    EXPECT_FALSE(verifyPin(nullptr, {1, 2, 3, 4}));
  }
  for (size_t i = 0; i < good.size(); ++i) {
    auto bad = good;
    bad[i] ^= 1;
    card.files[codePath] = bad;
    Storage.syncFilesystem();
    reboot();
    EXPECT_TRUE(settingsSecurityLocked()) << i;
    EXPECT_FALSE(verifyPin(nullptr, {1, 2, 3, 4}));
  }
  ASSERT_TRUE(Storage.remove(codePath));
  Storage.syncFilesystem();
  reboot();
  EXPECT_FALSE(settingsSecurityLocked());
}
TEST_F(SettingsCodeFile, MigrationWriteAndCommitFailuresRemainLockedAndCanRetry) {
  seedLegacy();
  card.readOnly = true;
  refreshSettingsSecurity();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_EQ(migrationMarker, 0);
  card.readOnly = false;
  failCommit = true;
  refreshSettingsSecurity();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_EQ(migrationMarker, 0);
  failCommit = false;
  reboot();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_EQ(migrationMarker, 1);
  EXPECT_TRUE(verifyPin(nullptr, {1, 2, 3, 4}));
}
TEST_F(SettingsCodeFile, TornCodeWriteLocksUntilSingleFileDeletion) {
  refreshSettingsSecurity();
  ASSERT_TRUE(storePin(nullptr, {1, 2, 3, 4}));
  card.cutWrite = card.writes;
  card.prefix = 12;
  EXPECT_THROW(storePin(nullptr, {4, 3, 2, 1}), PowerCut);
  reboot();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_FALSE(verifyPin(nullptr, {1, 2, 3, 4}));
  EXPECT_FALSE(verifyPin(nullptr, {4, 3, 2, 1}));
  ASSERT_TRUE(Storage.remove(codePath));
  Storage.syncFilesystem();
  reboot();
  EXPECT_FALSE(settingsSecurityLocked());
}
TEST_F(SettingsCodeFile, MissingCardAndUnreadableLegacyFailClosed) {
  card.present = false;
  refreshSettingsSecurity();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_EQ(migrationMarker, 0);
  card.present = true;
  legacyBlob = "corrupt legacy";
  refreshSettingsSecurity();
  EXPECT_TRUE(settingsSecurityLocked());
  EXPECT_EQ(migrationMarker, 1);
  EXPECT_FALSE(verifyPin(nullptr, {0, 0, 0, 0}));
  ASSERT_TRUE(Storage.remove(codePath));
  Storage.syncFilesystem();
  reboot();
  EXPECT_FALSE(settingsSecurityLocked());
}
TEST_F(SettingsCodeFile, InterruptedMigrationCannotUnlockAtAnyCardOperation) {
  seedLegacy();
  refreshSettingsSecurity();
  const int operations = card.events.size();
  for (int cut = 0; cut < operations; ++cut) {
    card = {};
    card.eager = true;
    migrationMarker = 0;
    seedLegacy();
    card.stop = cut;
    try {
      refreshSettingsSecurity();
    } catch (const PowerCut&) {
    }
    reboot();
    EXPECT_TRUE(settingsSecurityLocked()) << cut;
    EXPECT_TRUE(verifyPin(nullptr, {1, 2, 3, 4})) << cut;
  }
}
}  // namespace
