// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "NativeEvidence.h"
#include "booksync/storage/NativeArchive.h"
#include "booksync/storage/SourceFile.h"
namespace booksync::server {
class NativeDelivery final {
 public:
  NativeDelivery(storage::ScopeView scope, storage::LifecycleJournal& delivery, storage::PageJournal& pages,
                 storage::SourceFile::Closed admitted, void* context)
      : scope_(scope), delivery_(delivery), pages_(pages), admitted_(admitted), context_(context) {}
  bool run(bool (*drain)(void*));
  bool beforeFinish(const storage::JournalEntry&);
  bool claims(const storage::SourceIdentity&, void*, bool (*archive)(void*, std::string_view));

 private:
  storage::ScopeView scope_;
  storage::LifecycleJournal& delivery_;
  storage::PageJournal& pages_;
  storage::SourceFile::Closed admitted_;
  void* context_;
  std::array<char, 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                       storage::LifecycleJournal::MaxCheckpoint>
      scratch_{};
  // Cold worker metadata is reused across native rows and completion checks;
  // decoded full tuples must not accumulate on the 6 KiB task stack.
  struct Workspace {
    reader::OpenCapture opened{};
    reader::Sample sample{}, captured{};
    storage::JournalEntry child{};
    storage::PageEvent event{};
    std::string_view native{}, raw{};
  } workspace_;
  bool promote(const storage::JournalEntry&);
};
}  // namespace booksync::server
