// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AnnotationRecord.h"
#include "booksync/storage/FilePublish.h"

namespace booksync::server {
struct AnnotationReplicaKey {
  storage::ScopeView scope;
  storage::SourceIdentity source;
  AnnotationKind kind = AnnotationKind::Highlight;
  std::array<uint8_t, 16> nativeId{};
  std::string_view document;
};
enum class AnnotationReplicaState : uint8_t { Native, Preparing, Applied, Rejected, Retired };
enum class AnnotationReplicaLoad : uint8_t { Missing, Ready, Conflict, Unreadable };
struct AnnotationReplicaInfo {
  AnnotationReplicaState state = AnnotationReplicaState::Native;
  uint64_t nativeGeneration = 0;
  // Zero native-file hash denotes positively verified absence; an absent
  // prepared target is valid only for deletion. Source revision stays nonzero.
  storage::Revision before{}, after{};
  bool previous = false;
};
// One stable scoped native UUID. BNR1 retains both the old canonical row and
// the prepared replacement; the worker's native-file ledger reconciles their
// exact before/after SHA-256 across a cut. Framing alone grants no ownership:
// createNative is called only for a proven bound producer identity. No task,
// network, native file mutation, issuer or account inference is owned here.
// Caller holds the same sole-writer/closed-source lease across borrowed rows.
class AnnotationReplica final {
 public:
  using Admission = bool (*)(void*);
  AnnotationReplica(storage::PublishPaths paths, AnnotationReplicaKey key, char* scratch, size_t capacity,
                    Admission admission, void* context)
      : paths_(paths), key_(key), scratch_(scratch), capacity_(capacity), admission_(admission), context_(context) {}
  AnnotationReplica(const AnnotationReplica&) = delete;
  AnnotationReplica& operator=(const AnnotationReplica&) = delete;
  AnnotationReplicaLoad load(AnnotationReplicaInfo&);
  bool createNative(const AnnotationRecord&, uint64_t nativeGeneration);
  bool refreshNative(const AnnotationRecord&, uint64_t nativeGeneration);
  // The replacement may borrow row() storage while this instance remains
  // loaded under its exclusive lease. Other input/binding views outlive both
  // publication passes. An existing Preparing record is never replaced.
  bool prepare(const AnnotationRecord&, uint64_t nativeGeneration, const storage::Revision& before,
               const storage::Revision& after);
  // Retain unsupported remote values without claiming native application.
  bool reject(const AnnotationRecord&, uint64_t nativeGeneration);
  // Caller proves the retained positive-ack deletion-retirement ledger.
  bool retireKnown();
  bool markApplied(const storage::Revision& actualNativeHash);
  // Explicit worker recovery only after the native ledger proves which file
  // hash is expected. Never overwrite a damaged/conflicting current file.
  bool recover(const storage::Revision& actualNativeHash, const storage::Revision& expectedNativeHash);
  const AnnotationRecord* row(bool previous = false);

 private:
  static constexpr size_t Header = 184;
  storage::PublishPaths paths_;
  AnnotationReplicaKey key_;
  char* scratch_;
  size_t capacity_;
  Admission admission_;
  void* context_;
  std::array<char, Header> header_{};
  std::array<char, AnnotationRecordCodec::Header> rowHeader_{};
  std::array<char, 512> transfer_{};
  std::array<char, 256> preparedRow_{};
  AnnotationReplicaInfo info_{};
  AnnotationRecord decoded_{};
  size_t oldAt_ = 0, newAt_ = 0, oldBytes_ = 0, newBytes_ = 0;
  uint64_t serverId_ = 0, version_ = 0;
  bool loaded_ = false, conflict_ = false, decodedLatest_ = false;
  bool storageAdmitted() const;
  bool validKey() const;
  bool validRecord(const AnnotationRecord&, bool native) const;
  bool inputLoad(const AnnotationRecord&);
  bool disjoint(std::string_view) const;
  bool validate(FsFile&);
  bool decodeRecord(FsFile&, size_t);
  bool raw(const char* path, size_t offset, size_t count, AnnotationRecordSink);
  bool emit(bool replacement, size_t nextBytes, size_t previousAt, size_t previousBytes, size_t wholeBytes,
            AnnotationRecordSink);
  bool stageRow(const AnnotationRecord&);
  bool publish(const AnnotationRecord*, AnnotationReplicaInfo, bool createOnly);
  static bool validator(FsFile&, void*);
};
static_assert(sizeof(AnnotationReplica) <= 2048);
}  // namespace booksync::server
