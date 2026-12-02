// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookStatus.h"

#include <Logging.h>
namespace booksync {
bool BookStatus::same(const BookStatusRequest& request) const {
  return request.owner.owner == result_.owner.owner && request.owner.epoch == result_.owner.epoch &&
         request.book == result_.book && request.foreground == result_.foreground;
}
void BookStatus::retire(DeliveryTicket owner, uint64_t foreground) {
  if (owner.owner == result_.owner.owner && owner.epoch == result_.owner.epoch &&
      (!foreground || foreground == result_.foreground))
    result_.held = result_.canUndo = false;
}
BookStatusResult BookStatus::release(const BookStatusRequest& request) {
  auto value = result_;
  value.foreground = request.foreground;
  value.owner = request.owner;
  value.book = request.book;
  value.operation = request.operation;
  if (!same(request) || !request.token || request.token != result_.token || !result_.held) {
    value.outcome = BookStatusOutcome::Stale;
    return value;
  }
  result_.held = result_.canUndo = false;
  result_.operation = request.operation;
  result_.outcome = BookStatusOutcome::Released;
  ++result_.revision;
  return result_;
}
BookStatusResult BookStatus::execute(const BookStatusRequest& request, storage::ScopeView scope,
                                     const CatalogRow& row) {
  if (request.action != BookStatusAction::Set &&
      (!same(request) || !request.token || request.token != result_.token || !result_.held)) {
    auto stale = result_;
    stale.foreground = request.foreground;
    stale.owner = request.owner;
    stale.book = request.book;
    stale.operation = request.operation;
    stale.outcome = BookStatusOutcome::Stale;
    return stale;
  }
  if (request.action == BookStatusAction::Undo && !result_.canUndo) {
    auto stale = result_;
    stale.operation = request.operation;
    stale.outcome = BookStatusOutcome::Stale;
    return stale;
  }
  if (request.action == BookStatusAction::Release) return release(request);
  const bool retry = request.action == BookStatusAction::Set && same(request) && request.token &&
                     request.token == result_.token && result_.outcome == BookStatusOutcome::Error &&
                     request.desired == result_.status;
  BookStatusResult next;
  next.foreground = request.foreground;
  next.owner = request.owner;
  next.book = request.book;
  next.operation = request.operation;
  next.revision = result_.revision + 1;
  next.outcome = BookStatusOutcome::Error;
  next.token = request.action == BookStatusAction::Undo ? request.token : 0;
  if (request.action == BookStatusAction::Set && !source_.supports(request.desired)) {
    next.outcome = BookStatusOutcome::Blocked;
    return next;
  }
  if (!request.foreground || !request.operation || request.action > BookStatusAction::Release ||
      (request.action == BookStatusAction::Set &&
       (request.desired == ReadingStatus::Unknown || request.desired > ReadingStatus::WantToRead)) ||
      (!retry && !source_.prepare(scope, row, plan_)) || plan_.scope != scope || !plan_.document[0] ||
      plan_.document.back() || !plan_.proofBytes || plan_.proofBytes > plan_.proof.size() ||
      plan_.positionBytes > plan_.position.size()) {
    LOG_ERR("BSF", "Book status target unavailable");
    return next;
  }
  storage::LifecycleJournal journal(plan_.journalPaths());
  if (journal.recover() != storage::JournalResult::Ok) return next;
  Finish finish(journal, *this, finishScratch_.data(), finishScratch_.size());
  uint64_t intent = 0;
  ReadingStatus desired = request.desired;
  if (retry) {
    storage::JournalEntry original;
    FinishIntent value;
    if (journal.read(request.token, original, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
        original.adapter != scope.server || original.owner != scope.account ||
        original.document != plan_.document.data() || !Finish::decode(original.payload, value) ||
        value.desired.status != desired)
      return next;
    intent = request.token;
  } else if (request.action == BookStatusAction::Undo) {
    storage::JournalEntry original;
    FinishIntent value;
    if (journal.read(request.token, original, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
        original.adapter != scope.server || original.owner != scope.account ||
        original.document != plan_.document.data() || !Finish::decode(original.payload, value))
      return next;
    if (!source_.acceptsUndo(plan_, original)) {
      next.outcome = BookStatusOutcome::Stale;
      return next;
    }
    desired = value.before.status;
    const auto undone = finish.undo(request.token, scope.server, scope.account, intent);
    if (undone != storage::JournalResult::Ok) {
      next.outcome = undone == storage::JournalResult::Invalid ? BookStatusOutcome::Stale : BookStatusOutcome::Error;
      return next;
    }
  } else {
    // Later local choices are authoritative over an older saved catalog row.
    uint64_t cursor = 0;
    storage::JournalResult found;
    while ((found = journal.next(scope.server, scope.account, cursor, cursor)) == storage::JournalResult::Ok) {
      storage::JournalEntry entry;
      FinishIntent value;
      if (journal.read(cursor, entry, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok) return next;
      if (entry.document == plan_.document.data() && Finish::decode(entry.payload, value))
        plan_.before = entry.checkpoint == "BSFC1" ? value.before : value.desired;
    }
    if (found != storage::JournalResult::NotFound) return next;
    auto admitted = storage::JournalResult::Invalid;
    if (plan_.positionBytes) {
      uint64_t position = 0;
      admitted = journal.enqueue({0,
                                  scope.server,
                                  scope.account,
                                  plan_.document.data(),
                                  {plan_.position.data(), plan_.positionBytes},
                                  {plan_.proof.data(), plan_.proofBytes}},
                                 position);
      if (admitted == storage::JournalResult::Ok)
        admitted = finish.enqueue(position, scope.server, scope.account, plan_.document.data(), plan_.before, {desired},
                                  plan_.day.data(), intent);
    } else {
      admitted = finish.enqueueBook(scope.server, scope.account, plan_.document.data(), plan_.before, {desired},
                                    {plan_.proof.data(), plan_.proofBytes}, intent);
    }
    if (admitted != storage::JournalResult::Ok) return next;
  }
  if (!source_.apply(plan_, desired, intent)) {
    LOG_ERR("BSF", "Book status native apply retained for recovery");
    next.token = intent;
    next.status = desired;
    next.held = next.canUndo = request.action == BookStatusAction::Undo;
    result_ = next;
    return next;
  }
  next.token = intent;
  next.status = desired;
  next.held = request.action == BookStatusAction::Set;
  next.canUndo = next.held && source_.supports(plan_.before.status);
  next.outcome = next.held ? BookStatusOutcome::Saved : BookStatusOutcome::Undone;
  result_ = next;
  return result_;
}
}  // namespace booksync
