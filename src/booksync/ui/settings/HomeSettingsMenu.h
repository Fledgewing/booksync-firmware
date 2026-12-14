// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

#include "booksync/interface/SettingsMenu.h"
namespace booksync {
// Destinations, not screen/dialog titles. Fixed flash data; no menu allocation.
struct HomeSettingsMenu {
  enum class Destination : uint8_t {
    Widgets,
    RemindersPage,
    Device,
    Sync,
    ChangesPage,
    StoragePage,
    Reset,
    Restart,
    Back
  };
  struct Item {
    Destination destination;
    SettingsMenuLabel label;
  };
  inline static constexpr Item normal[] = {{Destination::Widgets, SettingsMenuLabel::WidgetsMenu},
                                           {Destination::RemindersPage, SettingsMenuLabel::RemindersMenu},
                                           {Destination::Device, SettingsMenuLabel::DeviceMenu},
                                           {Destination::Sync, SettingsMenuLabel::SyncMenu},
                                           {Destination::ChangesPage, SettingsMenuLabel::ChangesMenu},
                                           {Destination::StoragePage, SettingsMenuLabel::StorageMenu},
                                           {Destination::Reset, SettingsMenuLabel::ResetMenu}};
  static constexpr uint8_t count(bool hasRestartReport) { return 7 + hasRestartReport; }
  static constexpr Item item(unsigned i, bool hasRestartReport) {
    return i < 7                        ? normal[i]
           : i == 7 && hasRestartReport ? Item{Destination::Restart, SettingsMenuLabel::RestartMenu}
                                        : Item{Destination::Back, SettingsMenuLabel::BackMenu};
  }
};
}  // namespace booksync
