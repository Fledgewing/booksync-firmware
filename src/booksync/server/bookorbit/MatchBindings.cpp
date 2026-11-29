// SPDX-License-Identifier: GPL-3.0-or-later
#include "MatchBindings.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "booksync/reader/Capture.h"
namespace booksync::server {
bool MatchBindings::route(std::string_view book) {
  storage::Revision digest;
  if (!admitted_ || !admitted_(context_) || book.empty() || book.size() > 20 ||
      !storage::SourceFile::lookupDigest({scope_.server, scope_.account, book}, digest))
    return false;
  constexpr char hex[] = "0123456789abcdef";
  std::array<char, 65> key{};
  for (size_t i = 0; i < digest.bytes.size(); ++i) {
    key[i * 2] = hex[digest.bytes[i] >> 4];
    key[i * 2 + 1] = hex[digest.bytes[i] & 15];
  }
  std::snprintf(paths_[0].data(), paths_[0].size(), "/.booksync/match-%s.journal", key.data());
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "%s%s", paths_[0].data(), i == 1 ? ".tmp" : ".bak");
  return Storage.exists("/.booksync") || Storage.mkdir("/.booksync");
}
bool MatchBindings::remember(const storage::JournalEntry& entry, char* scratch, size_t capacity) {
  constexpr size_t required = 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                              storage::LifecycleJournal::MaxCheckpoint;
  const auto overlaps = [scratch, capacity](std::string_view value) {
    const auto a = reinterpret_cast<uintptr_t>(scratch), b = reinterpret_cast<uintptr_t>(value.data());
    return !value.empty() && (a <= b ? b - a < capacity : a - b < value.size());
  };
  if (!scratch || capacity < required || overlaps(entry.payload) || overlaps(entry.checkpoint)) {
    LOG_ERR("BSS", "Match receipt workspace unavailable or aliases its source");
    return false;
  }
  auto& matched = workspace_.matched;
  auto& opened = workspace_.opened;
  if (!(entry.acknowledged & 1) || entry.adapter != scope_.server || entry.owner != scope_.account ||
      !LifecycleMatch::decode(entry.checkpoint, matched) || !reader::Capture::decodeOpen(entry.payload, opened) ||
      !opened.bound || opened.binding.scope != scope_ || opened.binding.source != matched.source)
    return false;
  char book[24];
  std::snprintf(book, sizeof(book), "%llu", static_cast<unsigned long long>(matched.bookId));
  if (!route(book)) return false;
  storage::LifecycleJournal registry(paths(), {256 * 1024, 8});
  if (registry.recover() != storage::JournalResult::Ok) return false;
  uint64_t id = 0;
  storage::JournalResult next;
  while ((next = registry.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& prior = workspace_.entry;
    auto& proof = workspace_.priorProof;
    auto& source = workspace_.priorOpened;
    if (registry.read(id, prior, scratch, capacity) != storage::JournalResult::Ok ||
        !LifecycleMatch::decode(prior.checkpoint, proof) || !reader::Capture::decodeOpen(prior.payload, source) ||
        !source.bound || source.binding.scope != scope_ || proof.source != source.binding.source ||
        proof.bookId != matched.bookId)
      return false;
    if (proof.source == matched.source && source.path == opened.path && proof.bookFileId == matched.bookFileId &&
        proof.hash == matched.hash)
      return true;
  }
  if (next != storage::JournalResult::NotFound) return false;
  return registry.enqueue({0, scope_.server, scope_.account, "matched-source", entry.payload, entry.checkpoint}, id) ==
         storage::JournalResult::Ok;
}
bool MatchBindings::bind(const CatalogRow& row, storage::IndexRecord& out, char* scratch, size_t capacity) {
  if (!route(row.alias.data())) return false;
  storage::LifecycleJournal registry(paths(), {256 * 1024, 8});
  if (registry.recover() != storage::JournalResult::Ok) return false;
  uint64_t id = 0;
  unsigned candidates = 0;
  storage::SourceIdentity selected{};
  storage::JournalResult next;
  auto probe = makeUniqueNoThrow<storage::SourceFile>(admitted_, context_);
  if (!probe) return false;
  while ((next = registry.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& entry = workspace_.entry;
    auto& matched = workspace_.matched;
    auto& opened = workspace_.opened;
    if (registry.read(id, entry, scratch, capacity) != storage::JournalResult::Ok ||
        !LifecycleMatch::decode(entry.checkpoint, matched) || !reader::Capture::decodeOpen(entry.payload, opened) ||
        !opened.bound || opened.binding.scope != scope_ || matched.source != opened.binding.source)
      return false;
    char alias[24];
    std::snprintf(alias, sizeof(alias), "%llu", static_cast<unsigned long long>(matched.bookId));
    if (row.alias.data() != std::string_view(alias)) return false;
    if (opened.path.size() >= out.path.size()) return false;
    // Missing/changed source remains a server-only row, never a guessed path.
    std::memcpy(candidate_.data(), opened.path.data(), opened.path.size());
    candidate_[opened.path.size()] = 0;
    storage::Revision actual;
    if (!probe->fingerprint(candidate_.data(), actual) || actual != matched.source.revision) continue;
    if (++candidates == 1) {
      selected = matched.source;
      out.path = candidate_;
    }
  }
  if (next != storage::JournalResult::NotFound) return false;
  if (candidates == 1)
    out.source = selected;
  else {
    out.source = {};
    out.path.fill(0);
  }
  return true;
}
}  // namespace booksync::server
