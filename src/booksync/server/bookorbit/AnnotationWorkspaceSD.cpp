// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationWorkspaceSD.h"

#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace booksync::server {
namespace {
constexpr size_t index(AnnotationKind kind) { return size_t(kind); }
bool validKind(AnnotationKind kind) { return index(kind) < 2; }
bool equal(AnnotationProgress a, AnnotationProgress b) { return a.cursor == b.cursor && a.done == b.done; }
bool failed() {
  LOG_ERR("BSA", "Annotation workspace retained without advancement");
  return false;
}
}  // namespace
AnnotationWorkspaceSD::AnnotationWorkspaceSD(Account& account, storage::ScopeView scope, storage::SourceFile& file,
                                             AnnotationNative& native, const char* root, char* recordScratch,
                                             char* intentScratch, size_t capacity)
    : account_(account),
      session_(account.snapshot()),
      gate_(account, scope, file),
      scope_(scope),
      native_(native),
      root_(root),
      recordScratch_(recordScratch),
      intentScratch_(intentScratch),
      capacity_(capacity) {}
bool AnnotationWorkspaceSD::annotationAdmitted() const {
  const auto now = account_.snapshot();
  return (begun_ || initializing_) && native_.annotationAdmitted() && session_.syncReady &&
         session_.capabilities.sync && now.syncReady && now.capabilities.sync && now.syncOwner == session_.syncOwner &&
         now.ticket.owner == session_.ticket.owner && now.ticket.epoch == session_.ticket.epoch;
}
bool AnnotationWorkspaceSD::admit(void* context) {
  return static_cast<AnnotationWorkspaceSD*>(context)->annotationAdmitted();
}
bool AnnotationWorkspaceSD::issue(void* context, std::array<uint8_t, 16>& id) {
  auto& owner = *static_cast<AnnotationWorkspaceSD*>(context);
  return owner.annotationAdmitted() && owner.native_.issue(id);
}
bool AnnotationWorkspaceSD::slot(Slot& target, const char* role, AnnotationKind kind, uint64_t round, uint32_t row,
                                 bool pending, char* scratch) {
  if (!annotationAdmitted() || !root_ || !*root_ || std::strlen(root_) > 112 || !validKind(kind) || round >= MaxRounds)
    return failed();
  if (!Storage.ensureDirectoryExists(root_)) return failed();
  target.spool.reset();
  // The directory is adapter-private and selected by its opaque account/source
  // owner. A collision never authorizes another tuple: spool loads fail closed.
  const int n =
      std::snprintf(target.current.data(), target.current.size(), "%s/%016llx-%c", root_,
                    static_cast<unsigned long long>(entry_.id), kind == AnnotationKind::Highlight ? 'h' : 'b');
  if (n < 0 || size_t(n) >= target.current.size() || !Storage.ensureDirectoryExists(target.current.data()))
    return failed();
  const size_t offset = size_t(n);
  const int rest = std::snprintf(target.current.data() + offset, target.current.size() - offset, "/%s-%016llx-%04x",
                                 role, static_cast<unsigned long long>(round), unsigned(row));
  if (rest < 0 || size_t(rest) + offset + 5 > target.current.size()) return failed();
  std::snprintf(target.staging.data(), target.staging.size(), "%s.tmp", target.current.data());
  std::snprintf(target.backup.data(), target.backup.size(), "%s.bak", target.current.data());
  target.spool.emplace(storage::PublishPaths{target.current.data(), target.staging.data(), target.backup.data()},
                       binding_, kind, pending, scratch, capacity_, admit, this);
  return true;
}
bool AnnotationWorkspaceSD::frozen(AnnotationKind kind) {
  return slot(capture_, "capture", kind, 0, 0, false, recordScratch_) && capture_.spool->load(frozen_[index(kind)]);
}
bool AnnotationWorkspaceSD::begin(const storage::JournalEntry& entry, const MatchCheckpoint& match,
                                  AnnotationCapture& output) {
  begun_ = loaded_ = applied_ = pendingExists_ = false;
  initializing_ = true;
  struct Initializing {
    bool& flag;
    ~Initializing() { flag = false; }
  } initializing{initializing_};
  output = {};
  if (!recordScratch_ || !intentScratch_ || capacity_ < AnnotationRecordCodec::MaxBytes || !gate_.verify(entry) ||
      gate_.opened().binding.source != match.source || !native_.annotationAdmitted() ||
      !native_.annotationBoundTo(scope_, match.source, gate_.opened().path))
    return failed();
  const auto a = reinterpret_cast<uintptr_t>(recordScratch_), b = reinterpret_cast<uintptr_t>(intentScratch_);
  if (a <= b ? b - a < capacity_ : a - b < capacity_) return failed();
  entry_ = entry;
  binding_ = {scope_, match.source, entry.id, gate_.sample().nativeOpen, entry.payload, entry.document};
  for (const auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark}) {
    if (!slot(capture_, "capture", kind, 0, 0, false, recordScratch_)) return failed();
    if (!capture_.spool->load(frozen_[index(kind)])) {
      AnnotationSnapshot snapshot;
      if (!capture_.spool->unpublished() || !native_.snapshot(kind, entry_, snapshot) || !snapshot.rows ||
          snapshot.state.round || snapshot.state.cursor || snapshot.state.nextCursor || snapshot.state.nextDone ||
          !capture_.spool->create(snapshot.state, *snapshot.rows, snapshot.keys) ||
          !capture_.spool->load(frozen_[index(kind)]))
        return failed();
    }
    const auto& saved = frozen_[index(kind)];
    if (saved.round || saved.cursor || saved.nextCursor || saved.nextDone) return failed();
  }
  // All six policy flags must agree except known, which is conservative across
  // kinds. A mixed snapshot never gains complete-key deletion authority.
  if ((frozen_[0].flags & 31U) != (frozen_[1].flags & 31U)) return failed();
  const auto flags = frozen_[0].flags & frozen_[1].flags;
  const bool current = native_.annotationSnapshotCurrent(AnnotationKind::Highlight, frozen_[0].nativeGeneration) &&
                       native_.annotationSnapshotCurrent(AnnotationKind::Bookmark, frozen_[1].nativeGeneration);
  output = {scope_,
            binding_.source,
            session_.syncOwner,
            bool(flags & 1) && native_.annotationEnabled(),
            bool(flags & 2) && native_.annotationLegacyEnabled(),
            bool(flags & 4) && current,
            bool(flags & 8),
            bool(flags & 16),
            bool(flags & 32)};
  begun_ = annotationAdmitted();
  return begun_;
}
bool AnnotationWorkspaceSD::load(AnnotationKind kind, AnnotationProgress& progress, AnnotationPending& pending) {
  loaded_ = applied_ = pendingExists_ = false;
  progress = {};
  pending = {};
  if (!annotationAdmitted() || !validKind(kind) || !frozen(kind)) return failed();
  kind_ = kind;
  progress_ = {};
  round_ = 0;
  // Immutable round markers make an empty outgoing cursor distinct from the
  // first round. Restart never resends complete keys after an empty exchange.
  for (; round_ < MaxRounds; ++round_) {
    if (!slot(marker_, "round", kind, round_, 0, false, intentScratch_)) return failed();
    AnnotationSpoolState saved;
    if (!marker_.spool->load(saved)) {
      if (!marker_.spool->unpublished()) return failed();
      break;
    }
    if (saved.round != round_ || saved.cursor != progress_.cursor || saved.rows || saved.keys || saved.flags ||
        saved.nativeGeneration != frozen_[index(kind)].nativeGeneration || progress_.done ||
        saved.nextCursor > frozen_[index(kind)].rows)
      return failed();
    progress_ = {saved.nextCursor, saved.nextDone};
    if (progress_.done) {
      ++round_;
      break;
    }
  }
  if (progress_.done) {
    loaded_ = true;
    progress = progress_;
    return annotationAdmitted();
  }
  if (round_ >= MaxRounds || !slot(pending_, "reply", kind, round_, 0, true, recordScratch_)) return failed();
  if (pending_.spool->load(pendingState_)) {
    if (progress_.done || pendingState_.round != round_ || pendingState_.cursor != progress_.cursor ||
        !pendingState_.rows || pendingState_.flags ||
        pendingState_.nativeGeneration != frozen_[index(kind)].nativeGeneration ||
        pendingState_.nextCursor > frozen_[index(kind)].rows)
      return failed();
    pendingExists_ = true;
    pending = {true, {pendingState_.nextCursor, pendingState_.nextDone}, nullptr, pendingState_.rows, &changes_};
  } else if (!pending_.spool->unpublished()) {
    return failed();
  }
  loaded_ = true;
  progress = progress_;
  return annotationAdmitted();
}
bool AnnotationWorkspaceSD::batch(AnnotationKind kind, uint32_t cursor, AnnotationBatch& batch) {
  batch = {};
  if (!loaded_ || kind != kind_ || !annotationAdmitted() || pendingExists_ || progress_.done ||
      cursor != progress_.cursor || !frozen(kind) || cursor > frozen_[index(kind)].rows)
    return failed();
  batchOffset_ = cursor;
  const auto& saved = frozen_[index(kind)];
  batch.count = std::min<size_t>(LifecycleAnnotations::MaxChanges, saved.rows - cursor);
  batch.last = cursor + batch.count == saved.rows;
  batch.rowReader = &rows_;
  batch.keysIncluded = round_ == 0;
  batch.keyCount = batch.keysIncluded ? saved.keys : 0;
  batch.keyReader = batch.keysIncluded ? &keys_ : nullptr;
  return true;
}
const AnnotationRow* AnnotationWorkspaceSD::Rows::at(size_t i) {
  if (!owner.annotationAdmitted() || !owner.loaded_ || i >= LifecycleAnnotations::MaxChanges) return nullptr;
  const auto* record = owner.capture_.spool->at(owner.batchOffset_ + i);
  return record ? &record->change.row : nullptr;
}
const AnnotationKey* AnnotationWorkspaceSD::Keys::at(size_t i) {
  return owner.annotationAdmitted() && owner.round_ == 0 && owner.capture_.spool->key(i, key) ? &key : nullptr;
}
const AnnotationChange* AnnotationWorkspaceSD::Changes::at(size_t i) {
  if (!owner.annotationAdmitted() || !owner.pendingExists_) return nullptr;
  const auto* record = owner.pending_.spool->at(i);
  return record ? &record->change : nullptr;
}
const AnnotationRecord* AnnotationWorkspaceSD::ReplyRows::at(size_t i) {
  if (!reply || i >= reply->count) return nullptr;
  const auto* change = reply->reader ? reply->reader->at(i) : reply->changes ? reply->changes + i : nullptr;
  if (!change || !change->row.serverId) return nullptr;
  record = {};
  record.change = *change;
  record.origin = AnnotationOrigin::Remote;
  return &record;
}
bool AnnotationWorkspaceSD::stage(AnnotationKind kind, const AnnotationReply& reply, AnnotationProgress next) {
  if (!annotationAdmitted() || !loaded_ || kind != kind_ || pendingExists_ || progress_.done ||
      reply.result != MatchResult::Ok || !reply.count || reply.count > LifecycleAnnotations::MaxRemoteChanges ||
      next.cursor !=
          std::min<uint32_t>(progress_.cursor + LifecycleAnnotations::MaxChanges, frozen_[index(kind)].rows) ||
      next.done != (next.cursor == frozen_[index(kind)].rows && !reply.more) ||
      !slot(pending_, "reply", kind, round_, 0, true, recordScratch_))
    return failed();
  pendingState_ = {};
  pendingState_.round = round_;
  pendingState_.nativeGeneration = frozen_[index(kind)].nativeGeneration;
  pendingState_.cursor = progress_.cursor;
  pendingState_.nextCursor = next.cursor;
  pendingState_.nextDone = next.done;
  pendingState_.rows = uint32_t(reply.count);
  replyRows_.reply = &reply;
  const bool ok = pending_.spool->create(pendingState_, replyRows_);
  replyRows_.reply = nullptr;
  // Force subsequent application through load(), including this invocation.
  loaded_ = false;
  return ok && annotationAdmitted();
}
bool AnnotationWorkspaceSD::application(size_t i, const AnnotationRecord& incoming) {
  replyRows_.record = incoming;
  if (!native_.resolve(kind_, incoming.change, replyRows_.record.nativeId) ||
      !slot(intent_, "intent", kind_, round_, uint32_t(i), true, intentScratch_) ||
      !slot(result_, "result", kind_, round_, uint32_t(i), true, recordScratch_))
    return failed();
  auto state = pendingState_;
  state.rows = 1;
  // The small metadata controller borrows the two phase buffers. It never
  // allocates native records or a second full reply array.
  application_.emplace(*intent_.spool, *result_.spool, native_.projection(kind_), issue, this);
  return application_->run(replyRows_.record, state, receipts_.receipt);
}
bool AnnotationWorkspaceSD::apply(AnnotationKind kind, const AnnotationPending& pending, AnnotationApplied& applied) {
  applied = {};
  applied_ = false;
  if (!annotationAdmitted() || !loaded_ || kind != kind_ || !pendingExists_ || !pending.exists ||
      pending.count != pendingState_.rows || pending.reader != &changes_ ||
      !equal(pending.next, {pendingState_.nextCursor, pendingState_.nextDone}))
    return failed();
  // Preserve the companion's add/edit/delete order without a full reply array.
  // Each pass reads sequentially; pass the borrowed row directly so application
  // does not rewind the spool and rescan the prefix for every matching record.
  for (const auto op : {AnnotationOp::Add, AnnotationOp::Edit, AnnotationOp::Delete}) {
    for (size_t i = 0; i < pending.count; ++i) {
      const auto* incoming = pending_.spool->at(i);
      if (!incoming || (incoming->change.op == op && !application(i, *incoming))) return failed();
    }
  }
  applied_ = true;
  applied = {nullptr, pending.count, &receipts_};
  return annotationAdmitted();
}
bool AnnotationWorkspaceSD::result(size_t i, AnnotationReceipt& receipt) {
  receipt = {};
  if (!annotationAdmitted() || !applied_ || i >= pendingState_.rows ||
      !slot(result_, "result", kind_, round_, uint32_t(i), true, recordScratch_))
    return false;
  AnnotationSpoolState saved;
  if (!result_.spool->load(saved) || saved.rows != 1 || saved.keys || saved.round != round_ ||
      saved.cursor != pendingState_.cursor || saved.nextCursor != pendingState_.nextCursor ||
      saved.nextDone != pendingState_.nextDone || saved.nativeGeneration != pendingState_.nativeGeneration)
    return false;
  const auto* record = result_.spool->at(0);
  if (!record || record->verified || (record->change.op == AnnotationOp::Delete && !record->applied)) return false;
  receipt = {&record->change, record->applied, false};
  return true;
}
const AnnotationReceipt* AnnotationWorkspaceSD::Receipts::at(size_t i) {
  return owner.result(i, receipt) ? &receipt : nullptr;
}
bool AnnotationWorkspaceSD::finish(AnnotationKind kind, AnnotationProgress next) {
  if (!annotationAdmitted() || !loaded_ || kind != kind_ || progress_.done ||
      (pendingExists_ && (!applied_ || !equal(next, {pendingState_.nextCursor, pendingState_.nextDone}))) ||
      (!pendingExists_ && next.cursor != std::min<uint32_t>(progress_.cursor + LifecycleAnnotations::MaxChanges,
                                                            frozen_[index(kind)].rows)) ||
      !slot(marker_, "round", kind, round_, 0, false, intentScratch_))
    return failed();
  AnnotationSpoolState saved;
  saved.round = round_;
  saved.cursor = progress_.cursor;
  saved.nextCursor = next.cursor;
  saved.nextDone = next.done;
  saved.nativeGeneration = frozen_[index(kind)].nativeGeneration;
  if (!marker_.spool->create(saved, empty_)) return failed();
  progress_ = next;
  ++round_;
  applied_ = pendingExists_ = false;
  return annotationAdmitted();
}
bool AnnotationWorkspaceSD::markKnown() {
  if (!annotationAdmitted()) return failed();
  for (const auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark}) {
    AnnotationProgress progress;
    AnnotationPending pending;
    if (!load(kind, progress, pending) || !progress.done || pending.exists) return failed();
  }
  return native_.known(binding_) && annotationAdmitted();
}
}  // namespace booksync::server
