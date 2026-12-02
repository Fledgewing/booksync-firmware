// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookRemoval.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "BookFileAccess.h"
namespace booksync {
namespace {
bool removalFileAdmission(void* context) {
  return bookWriterIdle() && bookFileClosed(static_cast<const char*>(context));
}
}  // namespace
BookRemovalResult BookRemoval::reply(BookRemovalRequest request, BookRemovalOutcome outcome) {
  auto value = result_;
  value.owner = request.owner;
  value.book = request.book;
  value.foreground = request.foreground;
  value.operation = request.operation;
  value.outcome = outcome;
  ++value.revision;
  if (outcome == BookRemovalOutcome::Error) LOG_ERR("BSRM", "Local copy removal could not be confirmed");
  return value;
}
bool BookRemoval::same(BookRemovalRequest request, storage::ScopeView scope) const {
  return request.owner.owner == result_.owner.owner && request.owner.epoch == result_.owner.epoch &&
         request.book == result_.book && request.foreground == result_.foreground && request.foreground &&
         request.token && request.token == result_.token && request.operation > result_.operation &&
         scope.server == server_.data() && scope.account == account_.data();
}
bool BookRemoval::protectedFile() {
  if (!bookWriterIdle() || !bookFileClosed(path_.data())) return true;
  for (const char* suffix : {".tmp", ".bak"}) {
    std::snprintf(sibling_.data(), sibling_.size(), "%s%s", path_.data(), suffix);
    if (Storage.exists(sibling_.data())) return true;
  }
  return false;
}
bool BookRemoval::exact(const char* path) {
  auto file = makeUniqueNoThrow<storage::SourceFile>(removalFileAdmission, const_cast<char*>(path));
  if (!file) {
    LOG_ERR("BSRM", "Removal verification workspace unavailable");
    return false;
  }
  storage::Revision actual;
  return file->fingerprint(path, actual) && actual == fingerprint_;
}
bool BookRemoval::durableMove(const char* from, const char* to) {
  if (Storage.exists(to) || !removalFileAdmission(const_cast<char*>(from)) || !Storage.rename(from, to)) return false;
  return storage::FilePublish::syncParent(from) && storage::FilePublish::syncParent(to);
}
BookRemovalResult BookRemoval::previewRemoval(BookRemovalRequest request, storage::ScopeView scope, const char* path,
                                              storage::Revision expected) {
  if (removed_) return reply(request, BookRemovalOutcome::Blocked);
  result_ = {};
  receiptId_ = 0;
  auto next = reply(request, BookRemovalOutcome::None);
  const auto failed = [&]() { return reply(request, BookRemovalOutcome::Error); };
  if (!path || path[0] != '/' || !request.foreground || !request.operation || scope.server.empty() ||
      scope.account.empty() || scope.server.size() >= server_.size() || scope.account.size() >= account_.size() ||
      std::strlen(path) >= 192 || std::strstr(path, "/../") || std::strstr(path, "/./") || std::strstr(path, "//") ||
      std::strchr(path, '\\') || std::strstr(path, "/.booksync/"))
    return failed();
  std::snprintf(path_.data(), path_.size(), "%s", path);
  if (protectedFile()) return reply(request, BookRemovalOutcome::Blocked);
  storage::Revision routing;
  uint64_t token = 0;
  if (!issueBookIdentity(reinterpret_cast<uint8_t*>(&token), sizeof(token)) || !token ||
      !storage::SourceFile::lookupDigest({scope.server, scope.account, path_.data()}, routing))
    return failed();
  char hex[65]{};
  for (unsigned i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", routing.bytes[i]);
  std::snprintf(journals_[0].data(), journals_[0].size(), "/.booksync/removal-%s.journal", hex);
  for (unsigned i = 1; i < 3; ++i)
    std::snprintf(journals_[i].data(), journals_[i].size(), "%s%s", journals_[0].data(), i == 1 ? ".tmp" : ".bak");
  std::snprintf(trash_.data(), trash_.size(), "/.booksync/removed-%s-%016llx.payload", hex, (unsigned long long)token);
  storage::LifecycleJournal journal({journals_[0].data(), journals_[1].data(), journals_[2].data()});
  if (journal.recover() != storage::JournalResult::Ok || journal.pending() > 1) return failed();
  uint64_t retained = 0;
  if (journal.pending()) {
    storage::JournalEntry entry;
    if (journal.next(scope.server, scope.account, 0, retained) != storage::JournalResult::Ok ||
        journal.read(retained, entry, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
        entry.document != "payload" || entry.payload.size() != 1197 || entry.payload.substr(0, 4) != "BSRM" ||
        entry.acknowledged != storage::LifecycleJournal::AllPhases || entry.attempting || entry.payload[1028] ||
        entry.payload[1156] || std::strcmp(entry.payload.data() + 4, path_.data()))
      return failed();
    std::memcpy(receipt_.data(), entry.payload.data(), 1197);
    uint64_t prior = 0;
    for (unsigned i = 0; i < 8; ++i) prior |= uint64_t(uint8_t(receipt_[1189 + i])) << (8 * i);
    std::snprintf(trash_.data(), trash_.size(), "/.booksync/removed-%s-%016llx.payload", hex,
                  (unsigned long long)prior);
    if (!prior || std::strcmp(receipt_.data() + 1029, trash_.data())) return failed();
    std::memcpy(fingerprint_.bytes.data(), receipt_.data() + 1157, 32);
    if (expected != storage::Revision{} && fingerprint_ != expected) return failed();
    if (Storage.exists(trash_.data())) {
      if (Storage.exists(path_.data()) || !exact(trash_.data())) return failed();
      removed_ = true;
      receiptId_ = retained;
    } else {
      // Before-move admission, completed Undo or completed release interrupted
      // before receipt cleanup. No payload mutation is needed for recovery.
      if (Storage.exists(path_.data()) && !exact(path_.data())) return failed();
      if (journal.finish(retained) != storage::JournalResult::Ok) return failed();
      std::snprintf(trash_.data(), trash_.size(), "/.booksync/removed-%s-%016llx.payload", hex,
                    (unsigned long long)token);
    }
  }
  if (!removed_) {
    if (Storage.exists(trash_.data())) return failed();
    auto file = makeUniqueNoThrow<storage::SourceFile>(removalFileAdmission, path_.data());
    if (!file || !file->fingerprint(path_.data(), fingerprint_)) return failed();
    if (expected != storage::Revision{} && fingerprint_ != expected) return failed();
  }
  server_.fill(0);
  account_.fill(0);
  std::memcpy(server_.data(), scope.server.data(), scope.server.size());
  std::memcpy(account_.data(), scope.account.data(), scope.account.size());
  next.token = token;
  next.canUndo = removed_;
  next.outcome = removed_ ? BookRemovalOutcome::Removed : BookRemovalOutcome::Ready;
  result_ = next;
  return result_;
}
BookRemovalResult BookRemoval::execute(BookRemovalRequest request, storage::ScopeView scope) {
  if (!same(request, scope)) return reply(request, BookRemovalOutcome::Stale);
  if (protectedFile()) return reply(request, BookRemovalOutcome::Blocked);
  storage::LifecycleJournal journal({journals_[0].data(), journals_[1].data(), journals_[2].data()});
  if (journal.recover() != storage::JournalResult::Ok) return reply(request, BookRemovalOutcome::Error);
  if (request.action == BookRemovalAction::Remove) {
    if (result_.outcome != BookRemovalOutcome::Ready && !receiptId_) return reply(request, BookRemovalOutcome::Stale);
    if (!receiptId_) {
      if (!exact(path_.data()) || Storage.exists(trash_.data()) || !Storage.ensureDirectoryExists("/.booksync"))
        return reply(request, BookRemovalOutcome::Error);
      std::memcpy(receipt_.data(), "BSRM", 4);
      std::memcpy(receipt_.data() + 4, path_.data(), path_.size());
      std::memcpy(receipt_.data() + 1029, trash_.data(), trash_.size());
      std::memcpy(receipt_.data() + 1157, fingerprint_.bytes.data(), 32);
      for (unsigned i = 0; i < 8; ++i) receipt_[1189 + i] = char(result_.token >> (8 * i));
      if (journal.enqueue({0,
                           scope.server,
                           scope.account,
                           "payload",
                           {receipt_.data(), 1197},
                           {},
                           storage::LifecycleJournal::AllPhases},
                          receiptId_) != storage::JournalResult::Ok)
        return reply(request, BookRemovalOutcome::Error);
    }
    // A false rename/barrier can still expose the move. Reconcile the exact
    // receipt on retry; never overwrite a new copy or touch its sidecars.
    if (Storage.exists(path_.data())) {
      if (!exact(path_.data()) || !durableMove(path_.data(), trash_.data()))
        return reply(request, BookRemovalOutcome::Error);
    }
    if (!exact(trash_.data()) || !storage::FilePublish::syncParent(path_.data()) ||
        !storage::FilePublish::syncParent(trash_.data()))
      return reply(request, BookRemovalOutcome::Error);
    removed_ = true;
    result_ = reply(request, BookRemovalOutcome::Removed);
    result_.canUndo = true;
    return result_;
  }
  if (!removed_ || !receiptId_) return reply(request, BookRemovalOutcome::Stale);
  storage::JournalEntry receipt;
  if (journal.read(receiptId_, receipt, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
      receipt.adapter != scope.server || receipt.owner != scope.account ||
      receipt.payload != std::string_view(receipt_.data(), 1197))
    return reply(request, BookRemovalOutcome::Error);
  if (request.action == BookRemovalAction::Undo) {
    if (Storage.exists(trash_.data())) {
      if (Storage.exists(path_.data()) || !exact(trash_.data()) || !durableMove(trash_.data(), path_.data()))
        return reply(request, BookRemovalOutcome::Error);
    }
    if (!exact(path_.data()) || !storage::FilePublish::syncParent(path_.data()) ||
        !storage::FilePublish::syncParent(trash_.data()))
      return reply(request, BookRemovalOutcome::Error);
  } else if (request.action == BookRemovalAction::Release) {
    if (Storage.exists(trash_.data()) && (!exact(trash_.data()) || !Storage.remove(trash_.data())))
      return reply(request, BookRemovalOutcome::Error);
    if (!storage::FilePublish::syncParent(trash_.data())) return reply(request, BookRemovalOutcome::Error);
  } else
    return reply(request, BookRemovalOutcome::Stale);
  if (journal.finish(receiptId_) != storage::JournalResult::Ok) return reply(request, BookRemovalOutcome::Error);
  removed_ = false;
  result_ = reply(
      request, request.action == BookRemovalAction::Undo ? BookRemovalOutcome::Undone : BookRemovalOutcome::Released);
  result_.canUndo = false;
  receiptId_ = 0;
  return result_;
}
}  // namespace booksync
