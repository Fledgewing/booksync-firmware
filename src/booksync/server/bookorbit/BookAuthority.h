// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/storage/Identity.h"
#include "booksync/storage/LifecycleJournal.h"
namespace booksync::server {
// Routing by scoped alias never derives identity. Status and acquisition share
// one independently issued durable Book UUID, even before any edition exists.
class BookAuthority final {
 public:
  bool resolve(storage::ScopeView, std::string_view alias, storage::BookId&, char* scratch, size_t);
  bool retain(storage::ScopeView, std::string_view alias, const storage::BookId&, char* scratch, size_t);

 private:
  std::array<std::array<char, 128>, 3> paths_{};
  std::array<char, 20> payload_{};
  bool route(storage::ScopeView, std::string_view);
  bool access(storage::ScopeView, std::string_view, storage::BookId&, bool existing, char*, size_t);
};
}  // namespace booksync::server
