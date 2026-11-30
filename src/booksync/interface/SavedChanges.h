// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
enum class SavedChangesState : uint8_t { Unavailable, Ready, Near, Full, Checking, Recovered };
enum class SettingsResetState : uint8_t { Idle, Pending, Done, Failed };
enum class SavedChangesAction : uint8_t { Refresh, Sync, Review, ResetSettings, DismissRecovered };
struct SavedChangesView {
  uint64_t revision = 0;
  uint32_t waiting = 0, review = 0;
  SavedChangesState state = SavedChangesState::Unavailable;
  SettingsResetState reset = SettingsResetState::Idle;
};
struct SavedChangesRequest {
  uint64_t revision = 0;
  SavedChangesAction action = SavedChangesAction::Refresh;
};
}  // namespace booksync
