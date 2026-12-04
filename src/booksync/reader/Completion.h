// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <string_view>

#include "booksync/storage/Identity.h"
struct BookReadingStats;
struct GlobalReadingStats;
namespace booksync::reader {
// Serialized with the reader/network storage owner. Incoming only sets finished;
// explicit native user choices may also unfinish. Both use F20's same journal.
bool recoverCompletion();
bool setCompleted(const std::string& cache, BookReadingStats&, GlobalReadingStats&, bool completed, bool track,
                  bool incoming = false);
bool receiveCompletion(std::string_view path);
bool resolveReadingSource(storage::ScopeView, std::string_view, storage::SourceIdentity&);
bool bookCompleted(std::string_view path);
}  // namespace booksync::reader
