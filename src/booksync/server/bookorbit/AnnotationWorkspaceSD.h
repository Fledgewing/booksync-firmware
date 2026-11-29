// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <optional>

#include "AnnotationApplication.h"
#include "NativeCaptureGate.h"

namespace booksync::server {
struct AnnotationSnapshot {
  AnnotationSpoolState state;
  AnnotationRecordReader* rows = nullptr;
  AnnotationKeyReader* keys = nullptr;
};
// Worker-owned native boundary. Snapshot rows/keys are immutable across both
// publication passes. annotationAdmitted() proves the same pinned account/source lease
// remains held with readers/native editors excluded; it must not open files.
// resolve() uses the full scoped replica identity, rejects ambiguous aliases,
// and returns zero only for a genuinely new independently issued native slot.
class AnnotationNative {
 public:
  virtual ~AnnotationNative() = default;
  virtual bool annotationAdmitted() const = 0;
  // Concrete providers fence their immutable dependency binding against the
  // verified entry before any snapshot or private authority is created.
  virtual bool annotationBoundTo(storage::ScopeView, const storage::SourceIdentity&, std::string_view) const {
    return true;
  }
  virtual bool annotationEnabled() const = 0;
  virtual bool annotationLegacyEnabled() const = 0;
  virtual bool annotationSnapshotCurrent(AnnotationKind, uint64_t nativeGeneration) const = 0;
  virtual bool snapshot(AnnotationKind, const storage::JournalEntry&, AnnotationSnapshot&) = 0;
  virtual bool resolve(AnnotationKind, const AnnotationChange&, std::array<uint8_t, 16>&) = 0;
  virtual AnnotationProjection& projection(AnnotationKind) = 0;
  virtual bool issue(std::array<uint8_t, 16>&) = 0;
  virtual bool known(const AnnotationSpoolBinding&) = 0;
};
// Concrete immutable SD workspace. All filenames are routing hints: every load
// validates the complete binding through BAF1/BAP1. Separate monotonically
// numbered round markers advance only after the phase's positive remote ack;
// old captures/replies/intents/results remain inspectable. No native reader,
// network call, task, or payload allocation is owned here.
class AnnotationWorkspaceSD final : public AnnotationWorkspace {
 public:
  static constexpr uint64_t MaxRounds = 1024;
  AnnotationWorkspaceSD(Account&, storage::ScopeView, storage::SourceFile&, AnnotationNative&, const char* root,
                        char* recordScratch, char* intentScratch, size_t capacity);
  bool begin(const storage::JournalEntry&, const MatchCheckpoint&, AnnotationCapture&) override;
  bool load(AnnotationKind, AnnotationProgress&, AnnotationPending&) override;
  bool batch(AnnotationKind, uint32_t, AnnotationBatch&) override;
  bool stage(AnnotationKind, const AnnotationReply&, AnnotationProgress) override;
  bool apply(AnnotationKind, const AnnotationPending&, AnnotationApplied&) override;
  bool finish(AnnotationKind, AnnotationProgress) override;
  bool markKnown() override;

 private:
  struct Slot {
    std::array<char, 192> current{}, staging{}, backup{};
    std::optional<AnnotationSpool> spool;
  };
  struct Rows final : AnnotationRowReader {
    AnnotationWorkspaceSD& owner;
    explicit Rows(AnnotationWorkspaceSD& o) : owner(o) {}
    const AnnotationRow* at(size_t) override;
  } rows_{*this};
  struct Keys final : AnnotationKeyReader {
    AnnotationWorkspaceSD& owner;
    AnnotationKey key;
    explicit Keys(AnnotationWorkspaceSD& o) : owner(o) {}
    const AnnotationKey* at(size_t) override;
  } keys_{*this};
  struct Changes final : AnnotationChangeReader {
    AnnotationWorkspaceSD& owner;
    explicit Changes(AnnotationWorkspaceSD& o) : owner(o) {}
    const AnnotationChange* at(size_t) override;
  } changes_{*this};
  struct Receipts final : AnnotationReceiptReader {
    AnnotationWorkspaceSD& owner;
    AnnotationReceipt receipt;
    explicit Receipts(AnnotationWorkspaceSD& o) : owner(o) {}
    const AnnotationReceipt* at(size_t) override;
  } receipts_{*this};
  struct ReplyRows final : AnnotationRecordReader {
    const AnnotationReply* reply = nullptr;
    AnnotationRecord record;
    const AnnotationRecord* at(size_t) override;
  } replyRows_;
  struct EmptyRows final : AnnotationRecordReader {
    const AnnotationRecord* at(size_t) override { return nullptr; }
  } empty_;
  Account& account_;
  AccountSnapshot session_;
  NativeCaptureGate gate_;
  storage::ScopeView scope_;
  AnnotationNative& native_;
  const char* root_;
  char *recordScratch_, *intentScratch_;
  size_t capacity_;
  storage::JournalEntry entry_{};
  AnnotationSpoolBinding binding_{};
  std::array<AnnotationSpoolState, 2> frozen_{};
  Slot capture_, pending_, intent_, result_, marker_;
  std::optional<AnnotationApplication> application_;
  AnnotationSpoolState pendingState_{};
  AnnotationProgress progress_{};
  AnnotationKind kind_ = AnnotationKind::Highlight;
  uint64_t round_ = 0;
  uint32_t batchOffset_ = 0;
  bool begun_ = false, initializing_ = false, loaded_ = false, applied_ = false, pendingExists_ = false;
  bool annotationAdmitted() const;
  static bool admit(void*);
  static bool issue(void*, std::array<uint8_t, 16>&);
  bool slot(Slot&, const char* role, AnnotationKind, uint64_t round, uint32_t row, bool pending, char*);
  bool frozen(AnnotationKind);
  bool result(size_t, AnnotationReceipt&);
  bool application(size_t, const AnnotationRecord&);
};
static_assert(sizeof(AnnotationWorkspaceSD) <= 12 * 1024);
}  // namespace booksync::server
