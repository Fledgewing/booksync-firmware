// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookAuthority.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>

#include "booksync/services/BookFileAccess.h"
#include "booksync/storage/SourceFile.h"
namespace booksync::server {
bool BookAuthority::route(storage::ScopeView scope, std::string_view alias) {
  storage::Revision key;
  if (scope.server.empty() || scope.account.empty() || alias.empty() || alias.size() >= 128 ||
      !storage::SourceFile::lookupDigest({scope.server, scope.account, alias}, key))
    return false;
  constexpr char hex[] = "0123456789abcdef";
  char text[65]{};
  for (unsigned i = 0; i < 32; ++i) {
    text[2 * i] = hex[key.bytes[i] >> 4];
    text[2 * i + 1] = hex[key.bytes[i] & 15];
  }
  std::snprintf(paths_[0].data(), paths_[0].size(), "/.booksync/book-%s.authority", text);
  for (unsigned i = 1; i < 3; ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "%s%s", paths_[0].data(), i == 1 ? ".tmp" : ".bak");
  return true;
}
bool BookAuthority::access(storage::ScopeView scope, std::string_view alias, storage::BookId& book, bool existing,
                           char* scratch, size_t capacity) {
  if (!route(scope, alias)) return false;
  storage::LifecycleJournal authority({paths_[0].data(), paths_[1].data(), paths_[2].data()}, {4096, 1});
  if (authority.recover() != storage::JournalResult::Ok) return false;
  uint64_t id = 0;
  const auto next = authority.next(scope.server, scope.account, 0, id);
  if (next == storage::JournalResult::Ok) {
    storage::JournalEntry entry;
    if (authority.read(id, entry, scratch, capacity) != storage::JournalResult::Ok || authority.pending() != 1 ||
        entry.document != alias || entry.payload.size() != 20 || entry.payload.substr(0, 4) != "BSBI" ||
        entry.attempting || entry.acknowledged != storage::LifecycleJournal::AllPhases)
      return false;
    storage::BookId saved;
    std::memcpy(saved.bytes.data(), entry.payload.data() + 4, 16);
    if (saved == storage::BookId{} || (existing && saved != book)) return false;
    book = saved;
    return true;
  }
  if (next != storage::JournalResult::NotFound || authority.pending()) return false;
  if (!existing) {
    if (!issueBookIdentity(book.bytes.data(), book.bytes.size()) || book == storage::BookId{}) {
      LOG_ERR("BSID", "Book UUID entropy unavailable");
      return false;
    }
    book.bytes[6] = (book.bytes[6] & 15) | 64;
    book.bytes[8] = (book.bytes[8] & 63) | 128;
  }
  if (book == storage::BookId{}) return false;
  std::memcpy(payload_.data(), "BSBI", 4);
  std::memcpy(payload_.data() + 4, book.bytes.data(), 16);
  return authority.enqueue({0,
                            scope.server,
                            scope.account,
                            alias,
                            {payload_.data(), payload_.size()},
                            {},
                            storage::LifecycleJournal::AllPhases},
                           id) == storage::JournalResult::Ok;
}
bool BookAuthority::resolve(storage::ScopeView scope, std::string_view alias, storage::BookId& book, char* scratch,
                            size_t n) {
  return access(scope, alias, book, false, scratch, n);
}
bool BookAuthority::retain(storage::ScopeView scope, std::string_view alias, const storage::BookId& book, char* scratch,
                           size_t n) {
  auto saved = book;
  return access(scope, alias, saved, true, scratch, n);
}
}  // namespace booksync::server
