// SPDX-License-Identifier: GPL-3.0-or-later
#include "ReadOnlyCache.h"

#include <Logging.h>
#include <Memory.h>

#include <cstring>
namespace booksync::server {
bool ReadOnlyCache::prepare() {
  if (borrowed_) return scratch_ && capacity_;
  if (!owned_) owned_ = makeUniqueNoThrow<char[]>(2048);
  if (!owned_) {
    LOG_ERR("BSS", "2048-byte memo workspace allocation failed");
    return false;
  }
  scratch_ = owned_.get();
  capacity_ = 2048;
  return true;
}
bool ReadOnlyCache::load(const storage::SourceIdentity& source, bool progress, std::string_view& out) {
  out = {};
  if (!prepare() || !paths_.set(scope_, source, progress ? ".sweep-progress" : ".sweep-state")) return false;
  storage::LifecycleJournal journal(paths_.paths(), {16384, 1});
  storage::JournalEntry entry;
  return journal.recover() == storage::JournalResult::Ok && journal.pending() == 1 &&
         journal.read(1, entry, scratch_, capacity_) == storage::JournalResult::Ok && entry.adapter == scope_.server &&
         entry.owner == scope_.account && entry.document == (progress ? "progress" : "state") &&
         entry.payload.size() == 80 && !std::memcmp(entry.payload.data(), run_.data(), 16) &&
         !std::memcmp(entry.payload.data() + 16, source.book.bytes.data(), 16) &&
         !std::memcmp(entry.payload.data() + 32, source.edition.bytes.data(), 16) &&
         !std::memcmp(entry.payload.data() + 48, source.revision.bytes.data(), 32) && (out = entry.checkpoint, true);
}
bool ReadOnlyCache::save(const storage::SourceIdentity& source, bool progress, std::string_view value) {
  if (!prepare() || !paths_.set(scope_, source, progress ? ".sweep-progress" : ".sweep-state")) return false;
  storage::LifecycleJournal journal(paths_.paths(), {16384, 1});
  if (journal.recover() != storage::JournalResult::Ok) return false;
  char identity[80];
  std::memcpy(identity, run_.data(), 16);
  std::memcpy(identity + 16, source.book.bytes.data(), 16);
  std::memcpy(identity + 32, source.edition.bytes.data(), 16);
  std::memcpy(identity + 48, source.revision.bytes.data(), 32);
  // Old-run metadata is replaced atomically as an opaque memo, not re-used as
  // source authority. Reusing checkpoint alone would retain the old nonce.
  if (journal.pending()) {
    storage::JournalEntry entry;
    if (journal.read(1, entry, scratch_, capacity_) != storage::JournalResult::Ok) return false;
    if (entry.payload == std::string_view(identity, sizeof(identity)))
      return journal.checkpoint(1, value) == storage::JournalResult::Ok;
    // A disposable memo has no acknowledged effects to preserve. All handles
    // are closed; removing all old generations cannot affect durable projections.
    const auto paths = paths_.paths();
    for (const char* path : {paths.current, paths.staging, paths.backup})
      if (Storage.exists(path) && !Storage.remove(path)) return false;
    if (journal.recover() != storage::JournalResult::Ok) return false;
  }
  uint64_t id = 0;
  return journal.enqueue(
             {0, scope_.server, scope_.account, progress ? "progress" : "state", {identity, sizeof(identity)}, value},
             id) == storage::JournalResult::Ok;
}
ProgressReply MemoProgress::request(const SyncWriterToken& token, std::string_view, std::string_view,
                                    const ProgressQuery& query, bool reconcile) {
  readOnly_ = !query.deliver;
  if (query.deliver) return wire_.exchange(token, query, reconcile);
  std::string_view checkpoint, matched;
  ProgressValues value;
  if (cache_.load(source_, true, checkpoint)) {
    if (checkpoint == "projection") return saved_ ? saved_(context_) : ProgressReply{};
    MatchCheckpoint identity;
    if (LifecycleProgress::decode(checkpoint, matched, value) && LifecycleMatch::decode(matched, identity) &&
        identity.source == source_)
      return {ProgressResult::Ok, value};
    return {};
  }
  if (!cache_.save(source_, true, "attempt")) return {};
  return wire_.exchange(token, query, reconcile);
}
StateReply MemoState::exchange(const SyncWriterToken& token, const StateQuery& query, bool reconcile) {
  const bool mutate =
      !query.status.empty() || query.rating || query.ratingCleared || query.reviewPresent || query.reviewCleared;
  readOnly_ = !mutate;
  if (mutate) return wire_.exchange(token, query, reconcile);
  std::string_view checkpoint, matched;
  StateValues value;
  if (cache_.load(source_, false, checkpoint)) {
    if (checkpoint == "projection") return saved_ ? saved_(context_) : StateReply{};
    MatchCheckpoint identity;
    if (LifecycleState::decode(checkpoint, matched, value) && LifecycleMatch::decode(matched, identity) &&
        identity.source == source_)
      return {StateResult::Ok, value};
    return {};
  }
  if (!cache_.save(source_, false, "attempt")) return {};
  return wire_.exchange(token, query, reconcile);
}
}  // namespace booksync::server
