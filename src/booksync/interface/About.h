// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class AboutField : uint8_t {
  Device,
  Firmware,
  Build,
  FreeInkSdk,
  Chip,
  Cpu,
  Flash,
  Display,
  Resolution,
  Touch,
  FrontlightInfo,
  Rtc,
  Imu,
  SdTransport,
  SdCapacity,
  Psram,
  InternalFree,
  InternalMinimum,
  InternalLargest,
  PsramFree,
  PsramLargest,
  Uptime,
  Reset,
  Sdk,
  Count
};
// A single bounded value, formatted from the entry-time snapshot. No hardware
// handles, filesystem paths, settings, identifiers or book contents cross UI.
// An empty value means unavailable/absent and is omitted from the visible list.
struct AboutRow {
  AboutField field = AboutField::Device;
  std::array<char, 96> value{};
};
enum class AboutExportState : uint8_t { Idle, Pending, Saved, BackupRetained, RecoveryRequired, Failed };
struct AboutStatus {
  AboutExportState exportState = AboutExportState::Idle;
  bool bookAvailable = false;
};
class AboutSource {
 public:
  virtual ~AboutSource() = default;
  virtual AboutRow aboutRow(AboutField) const = 0;
  virtual AboutStatus aboutStatus() const = 0;
  virtual bool requestAboutExport(bool) = 0;
};
static_assert(sizeof(AboutRow) <= 100);
}  // namespace booksync
