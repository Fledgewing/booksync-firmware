// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include "booksync/services/SavedChanges.h"
namespace booksync::storage {
// Main-loop only, with storage ownership and reading excluded. Directory readers
// close before journal readers open (SdFat's single-reader constraint).
class SavedChangesScan final {
 public:
  bool inspect(SavedChangesSummary&);
 private:
  std::array<std::array<char, 128>, 3> names_{};
  bool journal(SavedChangesSummary&, bool outgoing);
};
static_assert(sizeof(SavedChangesScan) <= 384);
}  // namespace booksync::storage
