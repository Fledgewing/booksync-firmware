// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationApplication.h"

#include <Logging.h>

namespace booksync::server {
namespace {
bool identified(const std::array<uint8_t, 16>& id) {
  for (const auto byte : id)
    if (byte) return true;
  return false;
}
bool same(const AnnotationRow& a, const AnnotationRow& b) {
  return a.serverId == b.serverId && a.version == b.version && a.datetime == b.datetime && a.updated == b.updated &&
         a.start == b.start && a.end == b.end && a.format == b.format && a.drawer == b.drawer && a.color == b.color &&
         a.text == b.text && a.note == b.note && a.chapter == b.chapter && a.title == b.title && a.key == b.key &&
         a.page == b.page && a.fields == b.fields && a.pendingVerification == b.pendingVerification;
}
bool stateMatches(const AnnotationSpoolState& a, const AnnotationSpoolState& b) {
  return a.round == b.round && a.nativeGeneration == b.nativeGeneration && a.cursor == b.cursor &&
         a.nextCursor == b.nextCursor && a.nextDone == b.nextDone && a.flags == b.flags && a.rows == 1 && !a.keys;
}
bool changeMatches(const AnnotationRecord& saved, const AnnotationRecord& incoming) {
  return saved.change.op == incoming.change.op && same(saved.change.row, incoming.change.row) &&
         saved.origin == AnnotationOrigin::Remote && identified(saved.nativeId) &&
         (!identified(incoming.nativeId) || saved.nativeId == incoming.nativeId);
}
bool receiptMatches(const AnnotationRecord& saved, const AnnotationRecord& intent) {
  return saved.change.op == intent.change.op && saved.change.row.serverId == intent.change.row.serverId &&
         saved.change.row.version == intent.change.row.version && saved.nativeId == intent.nativeId &&
         saved.origin == AnnotationOrigin::Remote;
}
bool failed() {
  LOG_ERR("BSA", "Annotation application retained without acknowledgement");
  return false;
}
}  // namespace
bool AnnotationApplication::run(const AnnotationRecord& incoming, const AnnotationSpoolState& state,
                                AnnotationReceipt& receipt) {
  receipt = {};
  if (!intent_.pairsWith(result_) || !incoming.change.row.serverId || incoming.applied || incoming.verified ||
      state.rows != 1 || state.keys)
    return failed();
  if (!intent_.disjoint(&incoming, sizeof(incoming))) return failed();
  const auto& row = incoming.change.row;
  for (const auto part : {row.datetime, row.updated, row.start, row.end, row.format, row.drawer, row.color, row.text,
                          row.note, row.chapter, row.title, row.key})
    if (!intent_.disjoint(part.data(), part.size())) return failed();
  AnnotationSpoolState restored;
  if (!intent_.load(restored)) {
    if (!intent_.unpublished()) return failed();
    value_ = incoming;
    value_.origin = AnnotationOrigin::Remote;
    if (!identified(value_.nativeId) && (!issue_ || !issue_(context_, value_.nativeId) || !identified(value_.nativeId)))
      return failed();
    // create() rejects damaged, conflicting, backup-only or already published
    // authority. A failed load is never permission to replace existing bytes.
    if (!intent_.create(state, *this) || !intent_.load(restored)) return failed();
  }
  const auto* intent = intent_.at(0);
  if (!stateMatches(restored, state) || !intent || !changeMatches(*intent, incoming) || intent->applied ||
      intent->verified)
    return failed();
  const auto id = intent->nativeId;
  if (!result_.load(restored)) {
    if (!result_.unpublished()) return failed();
    bool applied = false;
    if (!projection_.project(*intent, state.nativeGeneration, applied)) return failed();
    // Deletions have no failed-application acknowledgement. Keep just the
    // intent so a later closed native attempt can still prove the deletion.
    if (intent->change.op == AnnotationOp::Delete && !applied) return failed();
    value_ = *intent;
    if (applied && (!projection_.projectionReceipt(*intent, value_.change.row) || !receiptMatches(value_, *intent)))
      return failed();
    value_.applied = applied;
    value_.verified = false;
    // Intent and result use disjoint reusable buffers. Native publication is
    // complete before a result exists; a cut here repeats the same UUID.
    if (!result_.create(state, *this) || !result_.load(restored)) return failed();
  }
  const auto* result = result_.at(0);
  if (!stateMatches(restored, state) || !result || !receiptMatches(*result, *intent) || result->nativeId != id ||
      result->verified || (intent->change.op == AnnotationOp::Delete && !result->applied))
    return failed();
  receipt = {&result->change, result->applied, false};
  return true;
}
}  // namespace booksync::server
