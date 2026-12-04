// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18nKeys.h>

#include <cstdint>
namespace booksync {
// Destinations, not screen/dialog titles. Fixed flash data; no menu allocation.
struct HomeSettingsMenu {
  enum class Destination : uint8_t { Widgets, Reminders, Device, Sync, SavedChanges, StoragePage, Reset, Restart, Back };
  struct Item {
    Destination destination;
    StrId label;
  };
  inline static constexpr Item normal[] = {
      {Destination::Widgets, StrId::STR_HOME_WIDGETS},       {Destination::Reminders, StrId::STR_REMINDERS},
      {Destination::Device, StrId::STR_C4_HUB_TITLE},        {Destination::Sync, StrId::STR_HOME_SYNC_NOW},
      {Destination::SavedChanges, StrId::STR_SAVED_CHANGES}, {Destination::StoragePage, StrId::STR_C4_STORAGE},
      {Destination::Reset, StrId::STR_SAVED_RESET}};
  static constexpr uint8_t count(bool hasRestartReport) { return 7 + hasRestartReport; }
  static constexpr Item item(unsigned i, bool hasRestartReport) {
    return i < 7                        ? normal[i]
           : i == 7 && hasRestartReport ? Item{Destination::Restart, StrId::STR_RECOVERY_CRASH_SUMMARY_TITLE}
                                        : Item{Destination::Back, StrId::STR_BACK};
  }
};
}  // namespace booksync
