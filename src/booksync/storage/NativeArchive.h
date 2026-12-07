// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "LifecycleJournal.h"
namespace booksync::storage {
// Immutable native producer generations plus a bounded streaming manifest.
// Archived files retain the exact F07 envelopes/IDs and remain recovery-readable.
// No remote acknowledgement, identity inference or old native-file mutation.
class NativeArchive final {
 public:
  static constexpr uint32_t MaxGenerations = 100000;
  NativeArchive(PublishPaths manifest, const char* snapshotStem) : manifest_(manifest), stem_(snapshotStem) {}
  JournalResult recover();
  JournalResult preserve(LifecycleJournal&, char* scratch, size_t capacity);
  JournalResult paths(uint32_t ordinal, PublishPaths&);
  uint32_t count() const { return ready_ ? count_ : 0; }

 private:
  PublishPaths manifest_;
  const char* stem_;
  const char* selected_ = nullptr;
  std::array<std::array<char, 128>, 3> names_{};
  uint32_t count_ = 0;
  uint64_t last_ = 0;
  bool ready_ = false;
  bool names(uint64_t, PublishPaths&);
  bool append(uint64_t, char* scratch);
  static bool validate(FsFile&, void*);
};
static_assert(sizeof(NativeArchive) <= 512);
// Read-only stream over indexed generations and the live producer. Global IDs
// deduplicate the overlap left by a cut between manifest publish and retirement.
class NativeRecords final {
 public:
  bool start();
  bool mayHaveRecords() const { return generation_ < archive_.count() || journal_.pending(); }
  JournalResult next(JournalEntry&, char* scratch, size_t capacity);

 private:
  NativeArchive archive_{
      {"/.booksync/reader.history", "/.booksync/reader.history.tmp", "/.booksync/reader.history.bak"},
      "/.booksync/reader-visit-"};
  LifecycleJournal journal_{
      {"/.booksync/reader.journal", "/.booksync/reader.journal.tmp", "/.booksync/reader.journal.bak"}};
  uint32_t generation_ = 0;
  uint64_t after_ = 0;
  bool select();
};
}  // namespace booksync::storage
