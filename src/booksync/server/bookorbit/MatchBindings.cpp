// SPDX-License-Identifier: GPL-3.0-or-later
#include "MatchBindings.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "NativeEvidence.h"
#include "booksync/reader/Capture.h"
#include "booksync/reader/PreparedCapture.h"
#include "booksync/storage/SourceAuthority.h"
#include "booksync/storage/SourcePaths.h"
namespace booksync::server {
bool MatchBindings::prepareExactWorkspace() {
  if (details_) return true;
  if (details_.init(admitted_, context_)) return true;
  LOG_ERR("BSC", "Exact binding workspace unavailable");
  return false;
}
bool MatchBindings::route(std::string_view book) {
  if (!prepareExactWorkspace()) return false;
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
  std::snprintf(details_->paths[0].data(), details_->paths[0].size(), "/.booksync/match-%s.journal", key.data());
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(details_->paths[i].data(), details_->paths[i].size(), "%s%s", details_->paths[0].data(),
                  i == 1 ? ".tmp" : ".bak");
  if (registryHintsEnabled_ && directoryReady_) return true;
  const bool ready = Storage.exists("/.booksync") || Storage.mkdir("/.booksync");
  if (registryHintsEnabled_) directoryReady_ = ready;
  return ready;
}
bool MatchBindings::prepareRegistryHints() {
  if (!registryHintsEnabled_ || registryHints_.ready()) return true;
  if (!admitted_ || !admitted_(context_)) return false;
  registryHints_.reset();
  auto directory = Storage.open("/.booksync", O_RDONLY);
  if (!directory || !directory.isDirectory()) {
    if (directory && !directory.close()) {
      LOG_ERR("BSC", "Binding directory close failed");
      return false;
    }
    registryHints_.disableAbsenceHints();
    registryHints_.complete();
    LOG_INF("BSC", "Binding directory hint unavailable; using exact lookups");
    return admitted_(context_);
  }
  // Canonical registry basenames are at most 82 bytes. Stream the directory;
  // no filename table, new file format or book-sized routing map is retained.
  char name[96];
  bool complete = false, valid = true;
  while (admitted_(context_)) {
    auto child = directory.openNextFile();
    if (!child) {
      complete = !directory.allocationFailed() && !directory.iterationFailed();
      break;
    }
    const auto size = child.getName(name, sizeof(name));
    valid = child.close();
    if (!valid) break;
    // Include same-named directories too: they must reach normal recovery's
    // malformed-artifact checks rather than being mistaken for absent files.
    if (size && size < sizeof(name))
      registryHints_.add({name, size});
    else
      registryHints_.disableAbsenceHints();
  }
  const bool closed = directory.close();
  if (!valid || !closed) {
    LOG_ERR("BSC", "Binding directory close failed");
    return false;
  }
  if (!admitted_(context_)) return false;
  if (!complete) {
    registryHints_.disableAbsenceHints();
    LOG_INF("BSC", "Binding directory hint incomplete; using exact lookups");
  }
  registryHints_.complete();
  return true;
}
bool MatchBindings::registryPossible() {
  const char* base = std::strrchr(details_->paths[0].data(), '/');
  return !registryHintsEnabled_ || registryHints_.possible(base ? base + 1 : details_->paths[0].data());
}
bool MatchBindings::remember(const storage::JournalEntry& entry, char* scratch, size_t capacity) {
  registryHints_.reset();
  return (entry.acknowledged & 1) && storeReceipt(entry, scratch, capacity, "matched-source") && retainSource(entry);
}
bool MatchBindings::retainSource(const storage::JournalEntry& entry) {
  if (!prepareExactWorkspace()) return false;
  auto& opened = details_->workspace.opened;
  auto& matched = details_->workspace.matched;
  if (entry.adapter != scope_.server || entry.owner != scope_.account ||
      !reader::Capture::decodeOpen(entry.payload, opened) || !LifecycleMatch::decode(entry.checkpoint, matched) ||
      !opened.bound || opened.binding.scope != scope_ || opened.binding.source != matched.source)
    return false;
  // Reusable opaque lookup only. Its full retained match/capture tuple is
  // verified again by the read-only sweep; this never acknowledges a phase.
  if (!details_->sourcePaths.set(scope_, matched.source, ".matched")) return false;
  storage::LifecycleJournal source(details_->sourcePaths.paths(), {16384, 1});
  if (source.recover() != storage::JournalResult::Ok) return false;
  if (source.pending()) return true;
  uint64_t id = 0;
  return source.enqueue({0, scope_.server, scope_.account, "matched-source", entry.payload, entry.checkpoint}, id) ==
         storage::JournalResult::Ok;
}
bool MatchBindings::storeReceipt(const storage::JournalEntry& entry, char* scratch, size_t capacity,
                                 std::string_view document) {
  if (!prepareExactWorkspace()) return false;
  registryHints_.reset();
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
  auto& matched = details_->workspace.matched;
  auto& opened = details_->workspace.opened;
  if (entry.adapter != scope_.server || entry.owner != scope_.account ||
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
    auto& prior = details_->workspace.entry;
    auto& proof = details_->workspace.priorProof;
    auto& source = details_->workspace.priorOpened;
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
  return registry.enqueue({0, scope_.server, scope_.account, document, entry.payload, entry.checkpoint}, id) ==
         storage::JournalResult::Ok;
}
bool MatchBindings::bind(const CatalogRow& row, storage::IndexRecord& out, char* scratch, size_t capacity,
                         uint64_t* file) {
  if (file) *file = 0;
  if (registryHintsEnabled_ && registryHints_.knownEmpty()) {
    const auto length = strnlen(row.alias.data(), row.alias.size());
    return admitted_ && admitted_(context_) && length && length <= 20;
  }
  if (!route(row.alias.data())) return false;
  if (!registryPossible()) return true;
  storage::LifecycleJournal registry(paths(), {256 * 1024, 8});
  if (registry.recover() != storage::JournalResult::Ok) return false;
  uint64_t id = 0;
  unsigned candidates = 0;
  storage::SourceIdentity selected{};
  storage::JournalResult next;
  while ((next = registry.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& entry = details_->workspace.entry;
    auto& matched = details_->workspace.matched;
    auto& opened = details_->workspace.opened;
    if (registry.read(id, entry, scratch, capacity) != storage::JournalResult::Ok ||
        !LifecycleMatch::decode(entry.checkpoint, matched) || !reader::Capture::decodeOpen(entry.payload, opened) ||
        !opened.bound || opened.binding.scope != scope_ || matched.source != opened.binding.source)
      return false;
    char alias[24];
    std::snprintf(alias, sizeof(alias), "%llu", static_cast<unsigned long long>(matched.bookId));
    if (row.alias.data() != std::string_view(alias)) return false;
    if (opened.path.size() >= out.path.size()) return false;
    // Missing/changed source remains a server-only row, never a guessed path.
    std::memcpy(details_->candidate.data(), opened.path.data(), opened.path.size());
    details_->candidate[opened.path.size()] = 0;
    if (closed_ && !closed_(context_, details_->candidate.data())) return false;
    storage::Revision actual;
    if (!details_->probe.fingerprint(details_->candidate.data(), actual) || actual != matched.source.revision) continue;
    if (!retainSource(entry)) return false;
    if (++candidates == 1) {
      selected = matched.source;
      if (file) *file = matched.bookFileId;
      out.path = details_->candidate;
    }
  }
  if (next != storage::JournalResult::NotFound) return false;
  if (candidates == 1)
    out.source = selected;
  else {
    out.source = {};
    out.path.fill(0);
    if (file) *file = 0;
  }
  return true;
}
storage::MatchStatus MatchBindings::retainedCopyClaim(const CatalogRow& row, std::string_view file, DownloadSpec& out,
                                                      char* scratch, size_t capacity, bool keepRevision) {
  if (registryHintsEnabled_ && registryHints_.knownEmpty()) {
    const auto length = strnlen(row.alias.data(), row.alias.size());
    return admitted_ && admitted_(context_) && length && length <= 20 ? storage::MatchStatus::Missing
                                                                      : storage::MatchStatus::Invalid;
  }
  if (!route(row.alias.data())) return storage::MatchStatus::Invalid;
  if (!registryPossible()) return storage::MatchStatus::Missing;
  storage::LifecycleJournal registry(paths(), {256 * 1024, 8});
  if (registry.recover() != storage::JournalResult::Ok) return storage::MatchStatus::Invalid;
  bool found = false;
  uint64_t id = 0;
  storage::JournalResult next;
  while ((next = registry.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& entry = details_->workspace.entry;
    auto& matched = details_->workspace.matched;
    auto& opened = details_->workspace.opened;
    if (registry.read(id, entry, scratch, capacity) != storage::JournalResult::Ok ||
        !LifecycleMatch::decode(entry.checkpoint, matched) || !reader::Capture::decodeOpen(entry.payload, opened) ||
        !opened.bound || opened.binding.scope != scope_ || matched.source != opened.binding.source)
      return storage::MatchStatus::Invalid;
    char alias[24];
    std::snprintf(alias, sizeof(alias), "%llu", static_cast<unsigned long long>(matched.bookFileId));
    if (file != alias) continue;
    if (opened.path.size() >= out.path.size()) return storage::MatchStatus::Invalid;
    if (found && (out.path.data() != opened.path || out.identity.book != matched.source.book ||
                  out.identity.edition != matched.source.edition))
      return storage::MatchStatus::Ambiguous;
    out.path.fill(0);
    std::memcpy(out.path.data(), opened.path.data(), opened.path.size());
    out.identity = matched.source;
    out.proof.fill(0);
    if (matched.hash.size() != 32) return storage::MatchStatus::Invalid;
    std::memcpy(out.proof.data(), matched.hash.data(), 32);
    if (!keepRevision) out.identity.revision = {};  // New bytes still require the existing verifier.
    found = true;
  }
  if (next != storage::JournalResult::NotFound) return storage::MatchStatus::Invalid;
  return found ? storage::MatchStatus::Unique : storage::MatchStatus::Missing;
}
bool MatchBindings::replaced(const DownloadSpec& spec, char* scratch, size_t capacity) {
  return link(spec, scratch, capacity, false);
}
bool MatchBindings::acquired(const DownloadSpec& spec, char* scratch, size_t capacity) {
  return link(spec, scratch, capacity, true);
}
bool MatchBindings::link(const DownloadSpec& spec, char* scratch, size_t capacity, bool first) {
  if (scope_ != storage::ScopeView{spec.server.data(), spec.account.data()} || !storage::valid(spec.identity) ||
      !route(spec.book.data()))
    return false;
  storage::LifecycleJournal registry(paths(), {256 * 1024, 8});
  if (registry.recover() != storage::JournalResult::Ok) return false;
  // A verified selection can extend only a retained exact book/file/edition
  // association. This is local F24 linking, never a remote phase ACK.
  uint64_t id = 0;
  bool found = false;
  storage::JournalResult next;
  while ((next = registry.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& entry = details_->workspace.entry;
    auto& matched = details_->workspace.matched;
    auto& opened = details_->workspace.opened;
    if (registry.read(id, entry, scratch, capacity) != storage::JournalResult::Ok ||
        !LifecycleMatch::decode(entry.checkpoint, matched) || !reader::Capture::decodeOpen(entry.payload, opened))
      return false;
    char file[24], book[24];
    std::snprintf(book, sizeof(book), "%llu", static_cast<unsigned long long>(matched.bookId));
    std::snprintf(file, sizeof(file), "%llu", static_cast<unsigned long long>(matched.bookFileId));
    if (first && (opened.binding.scope != scope_ || opened.path != spec.path.data() ||
                  matched.source.book != spec.identity.book || matched.source.edition != spec.identity.edition ||
                  spec.file.data() != std::string_view(file) || spec.book.data() != std::string_view(book)))
      return false;
    if (opened.binding.scope == scope_ && opened.path == spec.path.data() &&
        matched.source.book == spec.identity.book && matched.source.edition == spec.identity.edition &&
        spec.file.data() == std::string_view(file) && spec.book.data() == std::string_view(book))
      found = true;
  }
  if (next != storage::JournalResult::NotFound || (!first && !found)) return false;
  struct Link {
    std::array<char, 3500> bytes{};
    std::array<char, 1064> proof{};
    std::array<std::array<char, 192>, 3> authority{};
  };
  // Reused 5.1 KiB link codec, followed by <512-byte authority and <3 KiB
  // prepared binding objects: cold verified-link lifetime, too large for stack.
  static_assert(sizeof(Link) <= 6 * 1024);
  auto link = makeUniqueNoThrow<Link>();
  if (!link) {
    LOG_ERR("BSC", "Verified copy link codec unavailable");
    return false;
  }
  std::string_view proof;
  if (!NativeEvidence::proof(spec.proof.data(), {}, {}, link->proof.data(), link->proof.size(), proof)) return false;
  const std::string_view path(spec.path.data());
  const auto size = 80 + path.size() + scope_.server.size() + scope_.account.size() + proof.size();
  auto* payload = link->bytes.data();
  std::memcpy(payload, "BSO3", 4);
  const auto put = [](char* out, uint64_t n, size_t bytes) {
    for (size_t i = 0; i < bytes; ++i) out[i] = char(n >> (8 * i));
  };
  put(payload + 4, 1, 2);
  put(payload + 6, path.size(), 2);
  put(payload + 8, scope_.server.size(), 2);
  put(payload + 10, scope_.account.size(), 2);
  put(payload + 12, proof.size(), 2);
  std::memcpy(payload + 16, spec.identity.book.bytes.data(), 16);
  std::memcpy(payload + 32, spec.identity.edition.bytes.data(), 16);
  std::memcpy(payload + 48, spec.identity.revision.bytes.data(), 32);
  size_t at = 80;
  for (const auto part : {path, scope_.server, scope_.account, proof}) {
    std::memcpy(payload + at, part.data(), part.size());
    at += part.size();
  }
  auto* checkpoint = payload + size;
  std::memcpy(checkpoint, "BSM1", 4);
  std::memcpy(checkpoint + 4, payload + 16, 64);
  // The original validated aliases are decimal, bounded by the parser.
  const auto number = [](const char* text) {
    uint64_t value = 0;
    for (; *text >= '0' && *text <= '9'; ++text) value = value * 10 + (*text - '0');
    return value;
  };
  put(checkpoint + 68, number(spec.book.data()), 8);
  put(checkpoint + 76, number(spec.file.data()), 8);
  checkpoint[84] = 0;  // New locator compatibility requires a fresh F18 match.
  std::memcpy(checkpoint + 85, spec.proof.data(), 32);
  storage::Revision routeDigest;
  if (!storage::SourceFile::lookupDigest({scope_.server,
                                          scope_.account,
                                          path,
                                          {reinterpret_cast<const char*>(spec.identity.revision.bytes.data()), 32}},
                                         routeDigest))
    return false;
  constexpr char digits[] = "0123456789abcdef";
  char key[65]{};
  for (size_t i = 0; i < 32; ++i) {
    key[2 * i] = digits[routeDigest.bytes[i] >> 4];
    key[2 * i + 1] = digits[routeDigest.bytes[i] & 15];
  }
  std::snprintf(link->authority[0].data(), link->authority[0].size(), "/.booksync/source-%s.authority", key);
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(link->authority[i].data(), link->authority[i].size(), "%s%s", link->authority[0].data(),
                  i == 1 ? ".tmp" : ".bak");
  auto authority = makeUniqueNoThrow<storage::SourceAuthority>(
      storage::PublishPaths{link->authority[0].data(), link->authority[1].data(), link->authority[2].data()});
  if (!authority) {
    LOG_ERR("BSC", "Verified copy authority workspace unavailable");
    return false;
  }
  if (!authority->retain(scope_, spec.identity)) return false;
  storage::JournalEntry receipt{
      0, scope_.server, scope_.account, "verified-copy", {payload, size}, {checkpoint, LifecycleMatch::HeaderBytes}};
  if (!storeReceipt(receipt, scratch, capacity, "verified-copy")) return false;
  auto prepared = makeUniqueNoThrow<reader::PreparedCapture>(scope_, path);
  if (!prepared) {
    LOG_ERR("BSC", "Verified copy binding workspace unavailable");
    return false;
  }
  return prepared->save({payload, size});
}
}  // namespace booksync::server
