// SPDX-License-Identifier: GPL-3.0-or-later
#include "LifecycleFinish.h"

#include <Logging.h>

#include <cstring>
namespace booksync::server {
namespace {
uint64_t get(const char* at, unsigned n) {
  uint64_t value = 0;
  for (unsigned i = 0; i < n; ++i) value |= uint64_t(uint8_t(at[i])) << (8 * i);
  return value;
}
void put(char* at, uint64_t value, unsigned n) {
  for (unsigned i = 0; i < n; ++i) at[i] = char(value >> (8 * i));
}
bool values(const FinishValues& a, const FinishValues& b) {
  return a.status == b.status && a.ratingKnown == b.ratingKnown && a.rating == b.rating;
}
PhaseOutcome outcome(MatchResult result, int status) {
  if (status == 401 || status == 403) return PhaseOutcome::NotCommitted;
  return result == MatchResult::Uncertain ? PhaseOutcome::Uncertain : PhaseOutcome::Unavailable;
}
bool guarded(const FinishIntent& intent, const FinishValues& remote, bool rating) {
  if (rating) {
    if (intent.undoOf) return remote.ratingKnown && remote.rating == intent.before.rating;
    return !intent.before.ratingKnown || !remote.ratingKnown || remote.rating == intent.before.rating ||
           remote.rating == intent.desired.rating;
  }
  if (intent.undoOf) return remote.status == intent.before.status;
  return remote.status == ReadingStatus::Unknown || remote.status == intent.before.status ||
         remote.status == intent.desired.status;
}
}  // namespace
bool LifecycleFinish::current() const {
  const auto now = account_.snapshot();
  return session_.syncReady && session_.capabilities.sync && now.syncReady && now.capabilities.sync &&
         now.syncOwner == session_.syncOwner && now.syncOwner == http_.connectorOwner() &&
         now.ticket.owner == session_.ticket.owner && now.ticket.epoch == session_.ticket.epoch;
}
bool LifecycleFinish::decode(std::string_view bytes, std::string_view& matched, uint64_t& entry,
                             storage::LifecyclePhase& phase) {
  if (bytes.size() < HeaderBytes || bytes.size() > storage::LifecycleJournal::MaxCheckpoint ||
      bytes.substr(0, 4) != "BFH1" || bytes[4] != 1 || uint8_t(bytes[5]) < 1 || uint8_t(bytes[5]) > 4 ||
      get(bytes.data() + 6, 2) != bytes.size() - HeaderBytes || !get(bytes.data() + 8, 8))
    return false;
  MatchCheckpoint identity;
  const auto value = bytes.substr(HeaderBytes);
  if (!LifecycleMatch::decode(value, identity) && !((value.size() == 128 && value.substr(0, 4) == "BSBF") ||
                                                    (value.size() == 132 && value.substr(0, 8) == "BSFDBSBF")))
    return false;
  matched = value;
  entry = get(bytes.data() + 8, 8);
  phase = static_cast<storage::LifecyclePhase>(bytes[5]);
  return true;
}
PhaseOutcome LifecycleFinish::checkpoint(const FinishRequest& request, std::string_view matched) {
  const size_t size = HeaderBytes + matched.size();
  if (!output_ || size > capacity_ || size > storage::LifecycleJournal::MaxCheckpoint) return PhaseOutcome::Unavailable;
  std::memmove(output_ + HeaderBytes, matched.data(), matched.size());
  std::memcpy(output_, "BFH1", 4);
  output_[4] = 1;
  output_[5] = char(request.phase);
  put(output_ + 6, matched.size(), 2);
  put(output_ + 8, request.entry.id, 8);
  *request.confirmedCheckpoint = {output_, size};
  return PhaseOutcome::Checkpointed;
}
PhaseOutcome LifecycleFinish::run(const SyncWriterToken& token, const FinishRequest& request) {
  const auto phase = unsigned(request.phase);
  const auto& entry = request.entry;
  FinishIntent intent;
  MatchCheckpoint identity;
  std::string_view matched = entry.checkpoint;
  uint64_t receipt = 0;
  storage::LifecyclePhase receiptPhase{};
  if (phase < 1 || phase > 4 || !entry.id || entry.adapter != scope_.server || entry.owner != scope_.account ||
      entry.acknowledged != (1U << phase) - 1 || !request.confirmedCheckpoint || !current() ||
      !Finish::decode(entry.payload, intent) || intent.position != request.intent.position ||
      intent.undoOf != request.intent.undoOf || intent.day != request.intent.day ||
      !values(intent.before, request.intent.before) || !values(intent.desired, request.intent.desired))
    return PhaseOutcome::Unavailable;
  const bool known = matched.substr(0, 4) == "BFH1";
  if (known && !decode(entry.checkpoint, matched, receipt, receiptPhase)) return PhaseOutcome::Unavailable;
  if (!native_.resolve(matched, identity) || !native_.admits(entry, identity) || !current() ||
      HeaderBytes + matched.size() > capacity_ ||
      HeaderBytes + matched.size() > storage::LifecycleJournal::MaxCheckpoint)
    return PhaseOutcome::Unavailable;
  if (known && receipt == entry.id && receiptPhase == request.phase) {
    *request.confirmedCheckpoint = entry.checkpoint;
    return PhaseOutcome::Confirmed;
  }
  if (request.phase == storage::LifecyclePhase::Progress) {
    if (!native_.apply(entry, intent, identity)) return PhaseOutcome::Unavailable;
    if (!current()) return PhaseOutcome::Uncertain;
    return checkpoint(request, matched);
  }
  if (request.reconcile) {
    LOG_ERR("BFH", "Finish result unknown; retained");
    return PhaseOutcome::Uncertain;
  }
  const auto remote = http_.finishDetail(token, identity.bookId);
  if (!current()) return PhaseOutcome::Uncertain;
  if (remote.result != MatchResult::Ok) return outcome(remote.result, http_.lastStatus());
  const bool rating = request.phase == storage::LifecyclePhase::State;
  if (!guarded(intent, remote.value, rating)) {
    LOG_ERR("BFH", "Newer finish choice retained");
    return PhaseOutcome::Unavailable;
  }
  if (!native_.admits(entry, identity) || !current()) return PhaseOutcome::Unavailable;
  if (request.phase == storage::LifecyclePhase::Stats) {
    if (intent.desired.status == ReadingStatus::Finished && !intent.day.empty() && !identity.hash.empty()) {
      StateQuery query{identity.hash};
      query.status = "complete";
      query.statusModified = intent.day;
      const auto result = http_.exchange(token, query, false);
      if (!current()) return PhaseOutcome::Uncertain;
      if (result.result != StateResult::Ok)
        return outcome(result.result == StateResult::Uncertain ? MatchResult::Uncertain : MatchResult::Unavailable,
                       http_.lastStatus());
      if (!result.values.statusKnown || result.values.status != "complete") return PhaseOutcome::Unavailable;
    }
  } else if (request.phase == storage::LifecyclePhase::Annotations) {
    if (intent.desired.status != ReadingStatus::Unknown && remote.value.status != intent.desired.status) {
      const auto result = http_.finishStatus(token, identity.bookId, intent.desired.status);
      if (!current()) return PhaseOutcome::Uncertain;
      if (result != MatchResult::Ok) return outcome(result, http_.lastStatus());
    }
  } else if (intent.desired.ratingKnown &&
             (!remote.value.ratingKnown || remote.value.rating != intent.desired.rating)) {
    const auto result = http_.finishRating(token, identity.bookId, intent.desired.rating);
    if (!current()) return PhaseOutcome::Uncertain;
    if (result != MatchResult::Ok) return outcome(result, http_.lastStatus());
  }
  return current() ? checkpoint(request, matched) : PhaseOutcome::Uncertain;
}
}  // namespace booksync::server
