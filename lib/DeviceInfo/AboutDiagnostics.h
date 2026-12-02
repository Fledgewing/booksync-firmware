// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18n.h>

#include <cstddef>

#include "HalDeviceInfo.h"
namespace AboutDiagnostics {
enum class Field : uint8_t {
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
// Null means this snapshot has no diagnostic for the field; do not invent a value.
[[gnu::cold, gnu::noinline]] const char* value(const HalDeviceInfo::Snapshot&, Field, char*, size_t);
StrId label(Field);
}  // namespace AboutDiagnostics
