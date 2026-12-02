// SPDX-License-Identifier: GPL-3.0-or-later
#include "AboutRuntime.h"

#include <AppVersion.h>
#include <I18n.h>
#include <Logging.h>

#include <cstdio>

#include "SupportInfoExport.h"
namespace booksync {
namespace {
const char* presence(HalDeviceInfo::Presence p) {
  switch (p) {
    case HalDeviceInfo::Presence::Absent:
      return tr(STR_ABOUT_NOT_PRESENT);
    case HalDeviceInfo::Presence::Available:
      return tr(STR_ABOUT_AVAILABLE);
    case HalDeviceInfo::Presence::Simulated:
      return tr(STR_ABOUT_SIMULATED);
    default:
      return tr(STR_UNAVAILABLE);
  }
}
}  // namespace
void AboutRuntime::enterAboutRuntime() {
  snapshot_ = HalDeviceInfo::capture();
  status_ = {};
  status_.bookAvailable = SupportInfoExport::lastOpenedEpubAvailable();
}
AboutRow AboutRuntime::aboutRow(AboutField field) const {
  AboutRow row;
  row.field = field;
  auto* buf = row.value.data();
  const auto size = row.value.size();
  const auto& s = snapshot_;
  const char* value = tr(STR_NOT_SUPPORTED);
  const auto kib = [&](uint32_t bytes) {
    std::snprintf(buf, size, "%lu KiB", static_cast<unsigned long>(bytes / 1024));
  };
  switch (field) {
    case AboutField::Device:
      value = s.device;
      break;
    case AboutField::Firmware:
      value = AppVersion::version();
      break;
    case AboutField::Build:
      std::snprintf(buf, size, "%s / %s / %s", CROSSINK_FIRMWARE_DEVICE_TYPE, AppVersion::gitSha(),
                    AppVersion::gitDirtyFlag()[0] == '1'   ? tr(STR_ABOUT_MODIFIED)
                    : AppVersion::gitDirtyFlag()[0] == '0' ? tr(STR_ABOUT_CLEAN)
                                                           : tr(STR_UNAVAILABLE));
      break;
    case AboutField::FreeInkSdk:
      std::snprintf(buf, size, "%.7s", AppVersion::sdkSha());
      break;
    case AboutField::Chip:
      if (!s.simulated) std::snprintf(buf, size, "%s / %u", s.chip, s.chipRevision);
      break;
    case AboutField::Cpu:
      if (!s.simulated) std::snprintf(buf, size, tr(STR_ABOUT_CPU_FORMAT), s.cores, s.cpuMHz);
      break;
    case AboutField::Flash:
      if (!s.simulated) kib(s.flashBytes);
      break;
    case AboutField::Display:
      if (s.displayController && s.displayPanel)
        std::snprintf(buf, size, "%s / %s", s.displayController, s.displayPanel);
      else if (s.displayController || s.displayPanel)
        value = s.displayController ? s.displayController : s.displayPanel;
      break;
    case AboutField::Resolution:
      std::snprintf(buf, size, "%u x %u", s.width, s.height);
      break;
    case AboutField::Touch:
      value = presence(s.touch);
      if (s.touchController) std::snprintf(buf, size, "%s / %s", s.touchController, value);
      break;
    case AboutField::FrontlightInfo:
      value = presence(s.frontlight);
      break;
    case AboutField::Rtc:
      value = presence(s.rtc);
      break;
    case AboutField::Imu:
      value = presence(s.imu);
      break;
    case AboutField::SdTransport:
      value = s.simulated ? tr(STR_ABOUT_SIMULATED) : s.sdmmc ? "SDMMC" : "SPI";
      break;
    case AboutField::SdCapacity:
      if (s.simulated && s.sdReady)
        value = tr(STR_ABOUT_SIMULATED);
      else if (!s.sdReady || !s.sdBytes)
        value = tr(STR_UNAVAILABLE);
      else
        std::snprintf(buf, size, "%llu MiB", static_cast<unsigned long long>(s.sdBytes / (1024 * 1024)));
      break;
    case AboutField::Psram:
      if (!s.simulated) {
        if (s.psramTotal)
          kib(s.psramTotal);
        else
          value = presence(s.psram);
      }
      break;
    case AboutField::InternalFree:
      if (!s.simulated) kib(s.internalFree);
      break;
    case AboutField::InternalMinimum:
      if (!s.simulated) kib(s.internalMinimum);
      break;
    case AboutField::InternalLargest:
      if (!s.simulated) kib(s.internalLargest);
      break;
    case AboutField::PsramFree:
      if (!s.simulated) {
        if (s.psramTotal)
          kib(s.psramFree);
        else
          value = presence(s.psram);
      }
      break;
    case AboutField::PsramLargest:
      if (!s.simulated) {
        if (s.psramTotal)
          kib(s.psramLargest);
        else
          value = presence(s.psram);
      }
      break;
    case AboutField::Uptime:
      std::snprintf(buf, size, tr(STR_ABOUT_UPTIME_FORMAT), static_cast<unsigned long>(s.uptimeSeconds));
      break;
    case AboutField::Reset:
      if (!s.simulated) std::snprintf(buf, size, "%u", s.resetReason);
      break;
    case AboutField::Sdk:
      if (s.sdk) value = s.sdk;
      break;
    case AboutField::Count:
      value = tr(STR_UNAVAILABLE);
      break;
  }
  if (!buf[0]) std::snprintf(buf, size, "%s", value ? value : tr(STR_UNAVAILABLE));
  return row;
}
bool AboutRuntime::requestAboutExport(bool includeBook) {
  if (status_.exportState == AboutExportState::Pending || (includeBook && !status_.bookAvailable)) return false;
  includeBook_ = includeBook;
  status_.exportState = AboutExportState::Pending;
  return true;
}
bool AboutRuntime::workAboutRuntime() {
  if (status_.exportState != AboutExportState::Pending) return false;
  switch (SupportInfoExport::save(includeBook_)) {
    case SupportInfo::Result::Saved:
      status_.exportState = AboutExportState::Saved;
      break;
    case SupportInfo::Result::SavedBackupRetained:
      status_.exportState = AboutExportState::BackupRetained;
      break;
    case SupportInfo::Result::RecoveryRequired:
      status_.exportState = AboutExportState::RecoveryRequired;
      break;
    default:
      status_.exportState = AboutExportState::Failed;
      LOG_ERR("BSABOUT", "Support export failed");
      break;
  }
  includeBook_ = false;
  return true;
}
}  // namespace booksync
