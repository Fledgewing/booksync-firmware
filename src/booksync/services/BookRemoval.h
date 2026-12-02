// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/BookRemoval.h"
#include "booksync/storage/LifecycleJournal.h"
#include "booksync/storage/SourceFile.h"
namespace booksync {
// Optional foreground workspace. Only the payload is moved; every native
// sidecar retains its exact path. Release reclaims the held payload after Undo.
class BookRemoval final {
 public:
  BookRemovalResult previewRemoval(BookRemovalRequest, storage::ScopeView, const char* path,
                                   storage::Revision expected = {});
  BookRemovalResult execute(BookRemovalRequest, storage::ScopeView);
  const BookRemovalResult& result() const { return result_; }
  bool holdsPayload() const { return removed_; }

 private:
  BookRemovalResult result_{};
  std::array<char, 1025> path_{};
  std::array<char, 129> server_{}, account_{};
  std::array<char, 128> trash_{};
  std::array<std::array<char, 128>, 3> journals_{};
  std::array<char, 1029> sibling_{};
  std::array<char, 1200> receipt_{};
  std::array<char, 2048> scratch_{};
  storage::Revision fingerprint_{};
  uint64_t receiptId_ = 0;
  bool removed_ = false;
  bool same(BookRemovalRequest, storage::ScopeView) const;
  bool protectedFile();
  bool exact(const char*);
  bool durableMove(const char*, const char*);
  BookRemovalResult reply(BookRemovalRequest, BookRemovalOutcome);
};
static_assert(sizeof(BookRemoval) <= 8 * 1024);
}  // namespace booksync
