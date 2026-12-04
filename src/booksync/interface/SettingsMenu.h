// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
// Presentation tokens only. The composition root owns translation identifiers.
enum class SettingsMenuLabel : uint8_t {
  WidgetsMenu,
  RemindersMenu,
  DeviceMenu,
  SyncMenu,
  ChangesMenu,
  StorageMenu,
  ResetMenu,
  RestartMenu,
  BackMenu
};
}  // namespace booksync
