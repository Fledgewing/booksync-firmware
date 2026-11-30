// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/services/SavedChanges.h"
namespace booksync::storage {
// Main-loop only, with storage ownership and reading excluded. Each journal reader closes before the next one opens;
// the directory cursor reads a different path (SdFat forbids duplicate readers of the same file).
class SavedChangesScan final {
 public:
  bool inspect(SavedChangesSummary&);

 private:
  std::array<std::array<char, 128>, 3> names_{};
  bool journal(SavedChangesSummary&, bool outgoing);
};
static_assert(sizeof(SavedChangesScan) <= 384);
}  // namespace booksync::storage
