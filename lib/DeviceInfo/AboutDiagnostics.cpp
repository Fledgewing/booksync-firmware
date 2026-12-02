// SPDX-License-Identifier: GPL-3.0-or-later
#include "AboutDiagnostics.h"

#include <AppVersion.h>

#include <cstdio>
namespace AboutDiagnostics {
namespace {
constexpr StrId labels[] = {StrId::STR_ABOUT_DEVICE,
                            StrId::STR_ABOUT_FIRMWARE,
                            StrId::STR_ABOUT_BUILD,
                            StrId::STR_ABOUT_FREEINK_SDK,
                            StrId::STR_ABOUT_CHIP,
                            StrId::STR_ABOUT_CPU,
                            StrId::STR_ABOUT_FLASH,
                            StrId::STR_ABOUT_DISPLAY,
                            StrId::STR_ABOUT_RESOLUTION,
                            StrId::STR_ABOUT_TOUCH,
                            StrId::STR_FRONTLIGHT,
                            StrId::STR_ABOUT_RTC,
                            StrId::STR_ABOUT_IMU,
                            StrId::STR_ABOUT_SD_TRANSPORT,
                            StrId::STR_ABOUT_SD_CAPACITY,
                            StrId::STR_ABOUT_PSRAM,
                            StrId::STR_ABOUT_INTERNAL_FREE,
                            StrId::STR_ABOUT_INTERNAL_MINIMUM,
                            StrId::STR_ABOUT_INTERNAL_LARGEST,
                            StrId::STR_ABOUT_PSRAM_FREE,
                            StrId::STR_ABOUT_PSRAM_LARGEST,
                            StrId::STR_ABOUT_UPTIME,
                            StrId::STR_ABOUT_RESET,
                            StrId::STR_ABOUT_SDK};
static_assert(sizeof(labels) / sizeof(labels[0]) == unsigned(Field::Count));
const char* presence(HalDeviceInfo::Presence p) {
  switch (p) {
    case HalDeviceInfo::Presence::Absent:
      return nullptr;
    case HalDeviceInfo::Presence::Available:
      return tr(STR_ABOUT_AVAILABLE);
    case HalDeviceInfo::Presence::Simulated:
      return tr(STR_ABOUT_SIMULATED);
    default:
      return nullptr;
  }
}
}  // namespace
StrId label(Field field) { return labels[unsigned(field)]; }
const char* value(const HalDeviceInfo::Snapshot& s, Field field, char* buf, size_t size) {
  buf[0] = 0;
  const char* value = nullptr;
  const auto kib = [&](uint32_t bytes) {
    std::snprintf(buf, size, "%lu KiB", static_cast<unsigned long>(bytes / 1024));
  };
  switch (field) {
    case Field::Device:
      value = s.device;
      break;
    case Field::Firmware:
      value = AppVersion::version();
      break;
    case Field::Build:
      std::snprintf(buf, size, "%s / %s / %s", CROSSINK_FIRMWARE_DEVICE_TYPE, AppVersion::gitSha(),
                    AppVersion::gitDirtyFlag()[0] == '1'   ? tr(STR_ABOUT_MODIFIED)
                    : AppVersion::gitDirtyFlag()[0] == '0' ? tr(STR_ABOUT_CLEAN)
                                                           : tr(STR_UNAVAILABLE));
      break;
    case Field::FreeInkSdk:
      std::snprintf(buf, size, "%.7s", AppVersion::sdkSha());
      break;
    case Field::Chip:
      if (!s.simulated && s.chip) std::snprintf(buf, size, "%s / %u", s.chip, s.chipRevision);
      break;
    case Field::Cpu:
      if (!s.simulated && s.cores && s.cpuMHz) std::snprintf(buf, size, tr(STR_ABOUT_CPU_FORMAT), s.cores, s.cpuMHz);
      break;
    case Field::Flash:
      if (!s.simulated && s.flashBytes) kib(s.flashBytes);
      break;
    case Field::Display:
      if (s.displayController && s.displayPanel)
        std::snprintf(buf, size, "%s / %s", s.displayController, s.displayPanel);
      else if (s.displayController || s.displayPanel)
        value = s.displayController ? s.displayController : s.displayPanel;
      break;
    case Field::Resolution:
      std::snprintf(buf, size, "%u x %u", s.width, s.height);
      break;
    case Field::Touch:
      value = presence(s.touch);
      if (value && s.touchController) std::snprintf(buf, size, "%s / %s", s.touchController, value);
      break;
    case Field::FrontlightInfo:
      value = presence(s.frontlight);
      break;
    case Field::Rtc:
      value = presence(s.rtc);
      break;
    case Field::Imu:
      value = presence(s.imu);
      break;
    case Field::SdTransport:
      value = s.simulated ? tr(STR_ABOUT_SIMULATED) : s.sdmmc ? "SDMMC" : "SPI";
      break;
    case Field::SdCapacity:
      if (s.simulated && s.sdReady)
        value = tr(STR_ABOUT_SIMULATED);
      else if (!s.sdReady || !s.sdBytes)
        value = nullptr;
      else
        std::snprintf(buf, size, "%llu MiB", static_cast<unsigned long long>(s.sdBytes / (1024 * 1024)));
      break;
    case Field::Psram:
      if (!s.simulated && s.psramTotal) kib(s.psramTotal);
      break;
    case Field::InternalFree:
      if (!s.simulated) kib(s.internalFree);
      break;
    case Field::InternalMinimum:
      if (!s.simulated) kib(s.internalMinimum);
      break;
    case Field::InternalLargest:
      if (!s.simulated) kib(s.internalLargest);
      break;
    case Field::PsramFree:
      if (!s.simulated && s.psramTotal) kib(s.psramFree);
      break;
    case Field::PsramLargest:
      if (!s.simulated && s.psramTotal) kib(s.psramLargest);
      break;
    case Field::Uptime:
      std::snprintf(buf, size, tr(STR_ABOUT_UPTIME_FORMAT), static_cast<unsigned long>(s.uptimeSeconds));
      break;
    case Field::Reset:
      if (!s.simulated) std::snprintf(buf, size, "%u", s.resetReason);
      break;
    case Field::Sdk:
      if (s.sdk) value = s.sdk;
      break;
    case Field::Count:
      value = nullptr;
      break;
  }
  return buf[0] ? buf : value;
}
}  // namespace AboutDiagnostics
