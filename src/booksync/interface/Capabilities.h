#pragma once
#include "booksync/interface/Reminders.h"

namespace booksync {
// Capability presence does not imply connectivity or permission.
struct Capabilities {
  bool localReading = true;
  bool catalog = false;
  bool delivery = false;
  ReminderCapabilities reminders{};
  bool bookStatus = false;
  bool quickRefresh = false;  // Bounded changed-books validation, separate from exhaustive Sync.
};
}  // namespace booksync
