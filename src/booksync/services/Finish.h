// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ServerAdapter.h"
#include "booksync/interface/BookStatus.h"

namespace booksync {
enum class SyncResult : uint8_t;
struct FinishValues {
  ReadingStatus status = ReadingStatus::Unknown;
  bool ratingKnown = false;
  uint8_t rating = 0;  // Known zero explicitly clears; unknown never clears.
};
struct FinishIntent {
  uint64_t position = 0, undoOf = 0;
  FinishValues before, desired;
  std::string_view day;   // Empty when capture has no trustworthy date.
  bool bookOnly = false;  // V2: proven absence of a native position, never an invented one.
};
// Provider must prove this exact immutable account/document capture performed
// outgoing position delivery in F18e. A successful fetch is not this proof.
class FinishPositionProof {
 public:
  virtual ~FinishPositionProof() = default;
  virtual bool delivered(const storage::JournalEntry&) const = 0;
};
// Worker-only, externally serialized with every other journal user. Immutable
// captures and completed receipts share the lifecycle journal. Receipts are kept
// for restart-safe Undo/dedup; capacity blocks new intents, never evicts history.
// Borrowed scratch must be >= SyncOwner::ScratchBytes and disjoint from its
// scratch. Reuse worker storage, never allocate per intent or on the task stack.
class Finish final {
 public:
  Finish(storage::LifecycleJournal& journal, FinishPositionProof& proof, char* scratch, size_t capacity)
      : journal_(journal), proof_(proof), scratch_(scratch), capacity_(capacity) {}
  storage::JournalResult enqueue(uint64_t position, std::string_view adapter, std::string_view account,
                                 std::string_view document, FinishValues before, FinishValues desired,
                                 std::string_view day, uint64_t& id);
  storage::JournalResult enqueueBook(std::string_view adapter, std::string_view account, std::string_view document,
                                     FinishValues before, FinishValues desired, std::string_view proof, uint64_t& id);
  storage::JournalResult undo(uint64_t id, std::string_view adapter, std::string_view account, uint64_t& undoId);
  static bool recognizes(std::string_view payload) { return payload.substr(0, 4) == "BSFI"; }
  static bool decode(std::string_view payload, FinishIntent& out);
  static bool settled(const storage::JournalEntry&);

 private:
  friend class SyncOwner;
  storage::LifecycleJournal& journal_;
  FinishPositionProof& proof_;
  char* scratch_;
  size_t capacity_;
  storage::JournalResult positionPlan(const storage::JournalEntry&, bool& suppressState, bool& cancelPosition);
  storage::JournalResult positionDelivered(const storage::JournalEntry&);
  SyncResult step(const SyncWriterToken&, ServerAdapter&, const storage::JournalEntry&);
  bool ready() const;
};
// Each operation uses the sole writer token and scoped immutable event ID.
// State (finish day) -> Status (guarded against a newer remote choice) -> Rating
// (after status, including explicit clear) -> Apply (idempotent local writeback).
// Undo is a compensating intent with expected=original desired; reconciliation
// must prove the original result or noncommit before resending. Equality alone
// is not proof. Never overwrite a newer remote intent to implement Undo.
struct FinishRequest {
  const storage::JournalEntry& entry;
  FinishIntent intent;
  storage::LifecyclePhase phase;  // Stats=State, Annotations=Status, State=Rating, Progress=Apply.
  bool reconcile;
  // Adapter-owned bounded output, consumed synchronously on Confirmed or
  // Checkpointed. Preserve resolved identity inside any opaque result envelope.
  // Checkpointed saves a result before local Apply without acknowledging the
  // operation; unknown/unavailable replies retain the previous durable bytes.
  std::string_view* confirmedCheckpoint = nullptr;
};
}  // namespace booksync

namespace booksync {
// F20 incoming/local completion is independent of outgoing Finish. The native
// port preserves unrelated book/global fields and checks counter identities.
// One device-local journal serializes every completion change and reset.
struct CompletionPlan {
  std::string_view cache;
  std::array<uint8_t, 16> bookCounter{}, globalCounter{};
  uint32_t beforeCount = 0, afterCount = 0;
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  bool before = false, completed = true;
};
using IncomingCompletionPort = bool (*)(std::string_view path);
void bindIncomingCompletion(IncomingCompletionPort);
bool observeIncomingCompletion(std::string_view path);
class CompletionNative {
 public:
  virtual ~CompletionNative() = default;
  virtual bool book(const CompletionPlan&) = 0;
  virtual bool totals(const CompletionPlan&) = 0;
};
class IncomingFinish final {
 public:
  static constexpr size_t MaxBytes = 184;
  IncomingFinish(storage::PublishPaths paths, CompletionNative& native, char* scratch, size_t capacity)
      : paths_(paths), native_(native), scratch_(scratch), capacity_(capacity) {}
  // Recover first, before another completion/reset can change the totals.
  bool recover();
  bool apply(const CompletionPlan&);
  static bool decode(std::string_view, CompletionPlan&);

 private:
  storage::PublishPaths paths_;
  CompletionNative& native_;
  char* scratch_;
  size_t capacity_, size_ = 0, loaded_ = 0;
  std::array<char, MaxBytes> validation_{};
  uint32_t expected_ = 0;
  bool expecting_ = false;
  bool publish();
  static bool validate(FsFile&, void*);
};
}  // namespace booksync
