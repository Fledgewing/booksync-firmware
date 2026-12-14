#pragma once

#include <cstdint>

namespace booksync {
enum class Intent : uint8_t {
  Refresh,
  OpenLastBook,
  BrowseOnDevice,
  BrowseLibrary,
  OpenAccount,
  DismissUpgradeNotice,
  Sync,
  ConnectReminderTime,
  OpenStorage,
  ResumeSavedReading,
  QuickSync
};
// UI activation duration chooses intent; adapters never reinterpret a short activation as Full.
constexpr Intent refreshIntent(bool full) { return full ? Intent::Sync : Intent::QuickSync; }
enum class CommandStatus : uint8_t { Unsupported, Unavailable, Accepted };
}  // namespace booksync
