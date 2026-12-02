#include <AppVersion.h>
#include <gtest/gtest.h>

#include <algorithm>

#include "SupportInfoExport.h"
#include "booksync/system/AboutRuntime.h"
#include "booksync/ui/settings/About.h"
using namespace booksync;
namespace {
HalDeviceInfo::Snapshot sampled;
unsigned captures = 0, exports = 0;
bool available = false, included = false;
SupportInfo::Result exportResult = SupportInfo::Result::Saved;
struct Source : AboutSource {
  AboutRuntime runtime;
  void enter() { runtime.enterAboutRuntime(); }
  bool work() { return runtime.workAboutRuntime(); }
  AboutRow aboutRow(AboutField f) const override { return runtime.aboutRow(f); }
  AboutStatus aboutStatus() const override { return runtime.aboutStatus(); }
  bool requestAboutExport(bool book) override { return runtime.requestAboutExport(book); }
};
class AboutTest : public ::testing::Test {
 protected:
  void SetUp() override {
    sampled = {};
    sampled.device = "Fixture reader";
    sampled.chip = "Fixture chip";
    sampled.displayController = "Fixture display";
    sampled.sdk = "Fixture SDK";
    sampled.touch = sampled.frontlight = sampled.rtc = sampled.imu = HalDeviceInfo::Presence::Available;
    sampled.flashBytes = 16 * 1024 * 1024;
    sampled.width = 480;
    sampled.height = 800;
    sampled.cores = 2;
    sampled.cpuMHz = 240;
    sampled.sdReady = true;
    sampled.sdBytes = uint64_t(32) * 1024 * 1024 * 1024;
    sampled.psramTotal = 8 * 1024 * 1024;
    sampled.internalFree = 90 * 1024;
    sampled.uptimeSeconds = 123;
    sampled.resetReason = 3;
    captures = exports = 0;
    available = included = false;
    exportResult = SupportInfo::Result::Saved;
  }
};
}  // namespace
namespace HalDeviceInfo {
Snapshot capture() {
  ++captures;
  return sampled;
}
}  // namespace HalDeviceInfo
namespace AppVersion {
const char* version() { return "0.12 fixture"; }
const char* gitSha() { return "123456789"; }
const char* gitDirtyFlag() { return "0"; }
const char* sdkSha() { return "abcdef12345"; }
}  // namespace AppVersion
namespace SupportInfoExport {
bool lastOpenedEpubAvailable() { return available; }
SupportInfo::Result save(bool include) {
  ++exports;
  included = include;
  return exportResult;
}
}  // namespace SupportInfoExport
TEST_F(AboutTest, CapturesOnceAndPublishesFirmwareDeviceStorageAndMemory) {
  Source source;
  source.enter();
  EXPECT_STREQ(source.aboutRow(AboutField::Device).value.data(), "Fixture reader");
  EXPECT_STREQ(source.aboutRow(AboutField::Firmware).value.data(), "0.12 fixture");
  EXPECT_STREQ(source.aboutRow(AboutField::FreeInkSdk).value.data(), "abcdef1");
  EXPECT_STREQ(source.aboutRow(AboutField::Cpu).value.data(), "2 cores / 240 MHz");
  EXPECT_STREQ(source.aboutRow(AboutField::SdCapacity).value.data(), "32768 MiB");
  EXPECT_STREQ(source.aboutRow(AboutField::InternalFree).value.data(), "90 KiB");
  sampled.device = "Changed after entry";
  EXPECT_STREQ(source.aboutRow(AboutField::Device).value.data(), "Fixture reader");
  EXPECT_EQ(captures, 1u);
  EXPECT_EQ(exports, 0u);
}
TEST_F(AboutTest, SimulationAndMissingStorageRemainTruthfulAndBounded) {
  sampled.simulated = true;
  sampled.sdReady = false;
  Source source;
  source.enter();
  EXPECT_STREQ(source.aboutRow(AboutField::Cpu).value.data(), "");
  EXPECT_STREQ(source.aboutRow(AboutField::SdCapacity).value.data(), "");
  EXPECT_STREQ(source.aboutRow(AboutField::SdTransport).value.data(), "Simulated");
  for (unsigned i = 0; i < unsigned(AboutField::Count); ++i) {
    const auto row = source.aboutRow(AboutField(i));
    EXPECT_EQ(row.field, AboutField(i));
    EXPECT_NE(std::find(row.value.begin(), row.value.end(), '\0'), row.value.end());
  }
}
TEST_F(AboutTest, PagesReachEveryFieldAndBackCloses) {
  Source source;
  source.enter();
  AboutPanel panel(source);
  unsigned total = 0;
  for (unsigned p = 0; p < panel.pageCount(); ++p) {
    EXPECT_EQ(panel.page(), p);
    for (unsigned i = 0; i < panel.diagnosticCount(); ++i) EXPECT_EQ(unsigned(panel.row(i).field), total++);
    panel.activateAboutPanel(1);
  }
  EXPECT_EQ(total, unsigned(AboutField::Count));
  EXPECT_EQ(panel.page(), 0);
  panel.activateAboutPanel(0);
  EXPECT_EQ(panel.page(), panel.pageCount() - 1);
  panel.back();
  EXPECT_FALSE(panel.live());
}
TEST_F(AboutTest, ScopeAndPrivacyConfirmationCannotExportBeforeExplicitConfirm) {
  available = true;
  Source source;
  source.enter();
  AboutPanel panel(source);
  panel.activateAboutPanel(2);
  EXPECT_EQ(panel.scene(), AboutScene::Scope);
  panel.activateAboutPanel(2);
  EXPECT_EQ(panel.scene(), AboutScene::Confirm);
  EXPECT_TRUE(panel.includesBook());
  panel.activateAboutPanel(0);
  EXPECT_EQ(panel.scene(), AboutScene::Details);
  EXPECT_EQ(exports, 0u);
  EXPECT_FALSE(source.work());
  panel.activateAboutPanel(2);
  panel.activateAboutPanel(1);
  panel.activateAboutPanel(1);
  EXPECT_EQ(panel.scene(), AboutScene::Exporting);
  EXPECT_EQ(exports, 0u);
  ASSERT_TRUE(source.work());
  panel.refresh();
  EXPECT_EQ(panel.scene(), AboutScene::ExportResult);
  EXPECT_EQ(exports, 1u);
  EXPECT_FALSE(included);
  panel.back();
  EXPECT_EQ(panel.scene(), AboutScene::Details);
}
TEST_F(AboutTest, BookAvailabilityAndPendingRequestAndFailureResultsAreEnforced) {
  Source source;
  source.enter();
  AboutPanel panel(source);
  panel.activateAboutPanel(2);
  panel.activateAboutPanel(2);
  EXPECT_EQ(panel.scene(), AboutScene::Scope);
  EXPECT_FALSE(source.requestAboutExport(true));
  available = true;
  source.enter();
  ASSERT_TRUE(source.requestAboutExport(true));
  EXPECT_FALSE(source.requestAboutExport(false));
  exportResult = SupportInfo::Result::RecoveryRequired;
  EXPECT_TRUE(source.work());
  EXPECT_TRUE(included);
  EXPECT_EQ(source.aboutStatus().exportState, AboutExportState::RecoveryRequired);
  for (auto result : {SupportInfo::Result::SavedBackupRetained, SupportInfo::Result::Saved}) {
    ASSERT_TRUE(source.requestAboutExport(false));
    exportResult = result;
    EXPECT_TRUE(source.work());
    EXPECT_EQ(source.aboutStatus().exportState,
              result == SupportInfo::Result::Saved ? AboutExportState::Saved : AboutExportState::BackupRetained);
  }
}

TEST_F(AboutTest, RetainedExporterFailuresPublishFailureWithoutRepeatingTheWrite) {
  Source source;
  source.enter();
  for (auto result : {SupportInfo::Result::Failed, SupportInfo::Result::OutOfMemory}) {
    exportResult = result;
    ASSERT_TRUE(source.requestAboutExport(false));
    ASSERT_TRUE(source.work());
    EXPECT_EQ(source.aboutStatus().exportState, AboutExportState::Failed);
    const auto count = exports;
    EXPECT_FALSE(source.work());
    EXPECT_EQ(exports, count);
  }
}

TEST_F(AboutTest, ShortViewportPagesKeepEveryDiagnosticReachable) {
  Source source;
  source.enter();
  AboutPanel panel(source);
  panel.pageSize(1);
  EXPECT_EQ(panel.pageCount(), uint8_t(AboutField::Count));
  for (unsigned i = 0; i < unsigned(AboutField::Count); ++i) {
    ASSERT_EQ(panel.diagnosticCount(), 1);
    EXPECT_EQ(unsigned(panel.row(0).field), i);
    panel.activateAboutPanel(1);
  }
  EXPECT_EQ(panel.page(), 0);
  panel.pageSize(3);
  EXPECT_EQ(panel.pageCount(), SettingsListPage::pages(uint8_t(AboutField::Count), 3));
}

TEST_F(AboutTest, ClosedPanelCannotQueueSupportExport) {
  Source source;
  source.enter();
  AboutPanel panel(source);
  panel.back();
  ASSERT_FALSE(panel.live());
  panel.activateAboutPanel(2);
  panel.activateAboutPanel(1);
  panel.activateAboutPanel(1);
  EXPECT_FALSE(source.work());
  EXPECT_EQ(exports, 0u);
}

TEST_F(AboutTest, UnavailableFieldsAreOmittedButPhysicalX3KeepsRealMeasurements) {
  sampled.simulated = true;
  Source source;
  source.enter();
  AboutPanel panel(source);
  panel.pageSize(16);
  for (unsigned p = 0; p < panel.pageCount(); ++p) {
    for (unsigned i = 0; i < panel.diagnosticCount(); ++i) {
      EXPECT_NE(panel.row(i).value[0], 0);
      EXPECT_NE(panel.row(i).field, AboutField::Cpu);
      EXPECT_NE(panel.row(i).field, AboutField::Chip);
    }
    panel.activateAboutPanel(1);
  }
  sampled.simulated = false;
  sampled.psramTotal = 0;
  sampled.touch = sampled.frontlight = sampled.rtc = sampled.imu = HalDeviceInfo::Presence::Absent;
  source.enter();
  EXPECT_STREQ(source.aboutRow(AboutField::Cpu).value.data(), "2 cores / 240 MHz");
  EXPECT_STREQ(source.aboutRow(AboutField::Chip).value.data(), "Fixture chip / 0");
  EXPECT_EQ(source.aboutRow(AboutField::Psram).value[0], 0);
  EXPECT_EQ(source.aboutRow(AboutField::Touch).value[0], 0);
}
TEST_F(AboutTest, CompactListCapacityUsesSafeSpaceAndClamps) {
  EXPECT_EQ(SettingsListPage::fitSettingsRows(190, 600, 32, 16), 12);
  EXPECT_EQ(SettingsListPage::fitSettingsRows(162, 272, 32, 16), 3);
  EXPECT_EQ(SettingsListPage::fitSettingsRows(300, 200, 32, 16), 1);
  EXPECT_EQ(SettingsListPage::fitSettingsRows(0, 900, 32, 16), 16);
}
