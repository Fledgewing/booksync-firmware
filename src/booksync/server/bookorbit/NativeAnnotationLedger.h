// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LifecycleAnnotations.h"
#include "booksync/storage/FilePublish.h"

namespace booksync::server {
struct NativeAnnotationLedgerKey {
  storage::ScopeView scope;
  storage::SourceIdentity source;
  AnnotationKind kind = AnnotationKind::Highlight;
  std::string_view document;
};
struct NativeAnnotationLedgerValue {
  uint64_t generation = 0;
  // Exact closed native-file SHA-256; zero means positively verified absence,
  // not a missing source identity or failed read. Failed hashes never call us.
  storage::Revision before{}, after{};
  std::array<uint8_t, 16> target{};
  bool pending = false, known = false, retireDeletion = false;
};
enum class NativeAnnotationLedgerLoad : uint8_t { Missing, Ready, Conflict, Unreadable };
// Full-scoped native-file mutation ledger. The owner proves closed source and
// fresh namespace/producer authority. Unknown native changes advance generation;
// a prepared worker projection preserves it. No filesystem hash, native write,
// network, ownership issuance or remote acknowledgement is hidden here.
class NativeAnnotationLedger final {
 public:
  using Admission = bool (*)(void*);
  NativeAnnotationLedger(storage::PublishPaths paths, NativeAnnotationLedgerKey key, Admission admission, void* context)
      : paths_(paths), key_(key), admission_(admission), context_(context) {}
  NativeAnnotationLedgerLoad load(NativeAnnotationLedgerValue&);
  bool observe(const storage::Revision& actual, NativeAnnotationLedgerValue&);
  bool prepare(const std::array<uint8_t, 16>&, uint64_t generation, const storage::Revision& before,
               const storage::Revision& after, bool retireDeletion = false);
  bool finish(const std::array<uint8_t, 16>&, uint64_t generation, const storage::Revision& actual);
  bool markKnown();
  // Current-only ordinary reads. Explicit backup recovery retains unknown
  // pending native bytes instead of treating them as a new user generation.
  bool recover(const storage::Revision& actual);

 private:
  static constexpr size_t Header = 176, MaxBytes = Header + 3 * 128;
  storage::PublishPaths paths_;
  NativeAnnotationLedgerKey key_;
  Admission admission_;
  void* context_;
  std::array<char, MaxBytes> frame_{};
  NativeAnnotationLedgerValue value_{};
  storage::Revision recoveryHash_{};
  bool conflict_ = false, recovering_ = false;
  bool storageAdmitted() const;
  bool validKey() const;
  bool validValue(const NativeAnnotationLedgerValue&) const;
  bool validate(FsFile&);
  bool save(NativeAnnotationLedgerValue, bool createOnly = false);
  static bool validator(FsFile&, void*);
};
static_assert(sizeof(NativeAnnotationLedger) <= 1024);
}  // namespace booksync::server
