// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LiveAdapter.h"
#include "PhaseHttp.h"
#include "activities/reader/ProgressRecord.h"
namespace booksync::server {
using BookPositionMapper = bool (*)(std::string_view path, std::string_view privateCache,
                                    const progress_record::Fields&, char*, size_t, double&);
std::unique_ptr<BookStatusSource> liveBookStatus(LiveAdapter&, BookPositionMapper);
std::unique_ptr<BookStatusSource> liveBookStatus(LiveAdapter&);
// Serialized F20 phases; private binding and protocol values never leave plugin.
bool bookStatusIdentity(const storage::JournalEntry&, storage::LifecycleJournal&, char*, size_t, storage::BookId&);
bool isBookPosition(std::string_view);
PhaseOutcome deliverBookPosition(const SyncWriterToken&, const PhaseRequest&, PhaseHttp&, BookStatusSource&,
                                 storage::ScopeView, char*, size_t);
PhaseOutcome deliverBookStatus(const SyncWriterToken&, const FinishRequest&, PhaseHttp&, Account&, BookStatusSource&,
                               storage::ScopeView, char*, size_t);
}  // namespace booksync::server
