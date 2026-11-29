// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveSync.h"
#include <Logging.h>
#include <Memory.h>
#include <KOReaderDocumentId.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef SIMULATOR
#include <cstdlib>
#endif
#include "AnnotationNativeSD.h"
#include "booksync/reader/PreparedCapture.h"
#include "NativeProgress.h"
#include "MatchBindings.h"
#include "NativeDelivery.h"
#include "booksync/reader/Bridge.h"
#include "NativeState.h"
#include "booksync/services/SdIndexSource.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/SourceAuthority.h"
namespace booksync::server {
namespace {
void hex(const storage::Revision& value, std::array<char, 65>& out) {
  constexpr char digits[] = "0123456789abcdef";
  for (size_t i = 0; i < value.bytes.size(); ++i) {
    out[i * 2] = digits[value.bytes[i] >> 4];
    out[i * 2 + 1] = digits[value.bytes[i] & 15];
  }
  out.back() = 0;
}
bool same(DeliveryTicket a, DeliveryTicket b) { return a.owner == b.owner && a.epoch == b.epoch; }
struct CatalogFrame {
  storage::ProjectionStore store;
  CatalogRow row{};
  storage::IndexRecord record{};
  CatalogFrame(DeliveryTicket ticket, storage::ScopeView scope) : store(ticket.owner, ticket.epoch, scope) {}
};
}
LiveSync::LiveSync(Account& account, LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                   const SyncWorkRequest& request, SyncPublication& publication)
    : account_(account), adapter_(adapter), http_(http), login_(login), request_(request), publication_(publication) {}
LiveSync::~LiveSync() = default;
bool LiveSync::Paths::set(const char* prefix, std::string_view key, const char* suffix) {
  const auto n = std::snprintf(text[0].data(), text[0].size(), "%s%.*s%s", prefix, int(key.size()), key.data(), suffix);
  if (n <= 0 || size_t(n) + 4 >= text[0].size()) return false;
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(text[i].data(), text[i].size(), "%s%s", text[0].data(), i == 1 ? ".tmp" : ".bak");
  return Storage.exists("/.booksync") || Storage.mkdir("/.booksync");
}
bool LiveSync::admitted(void* raw) {
  auto& self = *static_cast<LiveSync*>(raw);
  const auto current = self.account_.snapshot();
  return self.request_.permitted && self.request_.permitted() && current.syncReady &&
      same(current.ticket, self.request_.owner) && current.syncOwner == self.login_.owner;
}
bool LiveSync::issue(void* raw, std::array<uint8_t, 16>& id) {
  auto& self = *static_cast<LiveSync*>(raw);
  if (!admitted(raw) || !self.request_.entropy || !self.request_.entropy(id.data(), id.size(), self.request_.context))
    return false;
  id[6] = (id[6] & 15) | 64;
  id[8] = (id[8] & 63) | 128;
  return true;
}
bool LiveSync::select() {
  storage::Revision lookup;
  // Lookup is routing only. UUIDs come exclusively from independent entropy.
  // Secret rotation retains account scope; another origin/user never borrows it.
  if (!admitted(this) || !storage::SourceFile::lookupDigest(
          {"BookSync sync connector v1", login_.origin.data(), login_.user.data()}, lookup)) return false;
  hex(lookup, scopeKey_);
  if (!scopePaths_.set("/.booksync/scope-", scopeKey_.data(), ".authority")) return false;
  SyncScopes scopes(scopePaths_.view());
  if (!scopes.select(lookup.bytes, request_.entropy, request_.context, scope_)) return false;
  std::snprintf(publication_.server.data(), publication_.server.size(), "%s", scope_.server.data());
  std::snprintf(publication_.account.data(), publication_.account.size(), "%s", scope_.account.data());
  if (!queuePaths_.set("/.booksync/queue-", scopeKey_.data(), ".journal")) return false;
  journal_ = makeUniqueNoThrow<storage::LifecycleJournal>(queuePaths_.view());
  journalScratch_ = makeUniqueNoThrow<char[]>(SyncOwner::ScratchBytes);
  output_ = makeUniqueNoThrow<char[]>(storage::LifecycleJournal::MaxCheckpoint);
  if (!journal_ || !journalScratch_ || !output_) {
    LOG_ERR("BSS", "Cannot allocate bounded sync journal owner");
    return false;
  }
  if (journal_->recover() != storage::JournalResult::Ok || pages_.recover() != storage::JournalResult::Ok) return false;
  delivery_ = makeUniqueNoThrow<NativeDelivery>(scope_.view(), *journal_, pages_, admitted, this);
  return bool(delivery_);
}
bool LiveSync::catalog() {
  auto frame = makeUniqueNoThrow<CatalogFrame>(request_.owner, scope_.view());
  if (!frame || !frame->store.recover() || !admitted(this) || !adapter_.startCatalog(request_.device)) return false;
  auto* source = adapter_.catalogSource();
  if (!source || !frame->store.begin()) return false;
  auto bindings = makeUniqueNoThrow<MatchBindings>(scope_.view(), admitted, this);
  if (!bindings) { source->cancel(); return false; }
  bool committed = false;
  while (admitted(this)) {
    const auto step = source->next(frame->row);
    if (!admitted(this) || step == CatalogStep::Error) break;
    if (step == CatalogStep::End) {
      committed = frame->store.commit();
      break;
    }
    frame->record = {};
    frame->record.title = frame->row.title;
    frame->record.titleTruncated = frame->row.titleTruncated;
    if (!bindings->bind(frame->row, frame->record, journalScratch_.get(), SyncOwner::ScratchBytes) ||
        !frame->store.append(frame->row, frame->record)) break;
  }
  source->cancel();
  frame->store.cancel();
  publication_.catalog = committed;
  return committed;
}
bool LiveSync::drain() {
  SyncObserver observer = nullptr;
#ifdef SIMULATOR
  observer = [](SyncCheckpoint point, uint64_t, unsigned phase, void*) {
    const auto* requested = std::getenv("BOOKSYNC_LIBRARY_SYNC_PHASE_CUT");
    if (!requested) return;
    char actual[32];
    const char* stage = point == SyncCheckpoint::AckStored ? "ack" :
                        point == SyncCheckpoint::RemoteReturned ? "return" : "other";
    std::snprintf(actual, sizeof(actual), "%s-%u", stage, phase);
    if (!std::strcmp(requested, actual)) { std::fflush(nullptr); std::_Exit(86); }
  };
#endif
  SyncOwner owner(*journal_, adapter_, scope_.server.data(), scope_.account.data(), journalScratch_.get(),
                  SyncOwner::ScratchBytes, observer);
  if (owner.activate() != SyncResult::Ready) return false;
  while (admitted(this)) {
    uint64_t id = 0;
    const auto next = journal_->next(scope_.server.data(), scope_.account.data(), 0, id);
    if (next == storage::JournalResult::NotFound) return true;
    storage::JournalEntry entry;
    if (next != storage::JournalResult::Ok ||
        journal_->read(id, entry, journalScratch_.get(), SyncOwner::ScratchBytes) != storage::JournalResult::Ok)
      return false;
    if (entry.acknowledged == 1 && entry.checkpoint.substr(0, 4) == "BSM1") {
      auto bindings = makeUniqueNoThrow<MatchBindings>(scope_.view(), admitted, this);
      auto scratch = makeUniqueNoThrow<char[]>(SyncOwner::ScratchBytes);
      if (!bindings || !scratch || !bindings->remember(entry, scratch.get(), SyncOwner::ScratchBytes)) return false;
    }
    if (!entry.acknowledged && !entry.attempting && !freeze(entry)) return false;
    if (entry.acknowledged == storage::LifecycleJournal::AllPhases && !delivery_->beforeFinish(entry)) return false;
    const auto result = owner.step();
    if (result != SyncResult::Advanced && result != SyncResult::Completed) return false;
  }
  return false;
}
bool LiveSync::inspect() {
  struct Scan {
    SdIndexSource source;
    storage::IndexRecord row{};
    storage::SourceFile probe;
    explicit Scan(LiveSync* owner) : probe(admitted, owner) {}
  };
  auto scan = makeUniqueNoThrow<Scan>(this);
  if (!scan || !scan->source.start()) return false;
  auto source = scan->source.source();
  bool complete = false;
  for (uint32_t seen = 0; admitted(this) && seen < storage::Index::MaxBooks;) {
    const auto step = source.next(source.context, scan->row);
    if (step == ScanStep::End) { complete = true; break; }
    if (step == ScanStep::Error) break;
    if (step != ScanStep::Record) continue;
    ++seen;
    const char* path = scan->row.path.data();
    const char* extension = std::strrchr(path, '.');
    if (!extension) continue;
    const uint16_t format = !strcasecmp(extension, ".epub") ? 1 : !strcasecmp(extension, ".txt") ? 3 : 2;
    storage::Revision revision, route;
    if (!scan->probe.fingerprint(path, revision) || !storage::SourceFile::lookupDigest(
          {scope_.server.data(), scope_.account.data(), path,
           {reinterpret_cast<const char*>(revision.bytes.data()), revision.bytes.size()}}, route)) break;
    hex(route, sourceKey_);
    if (!authorityPaths_.set("/.booksync/source-", sourceKey_.data(), ".authority")) break;
    auto authority = makeUniqueNoThrow<storage::SourceAuthority>(authorityPaths_.view());
    storage::SourceIdentity identity;
    if (!authority || !authority->issue(scope_.view(), revision, request_.entropy, request_.context, identity)) break;
    // Partial MD5 is private protocol evidence only; the full SHA and independent
    // UUID authority above remain the sole local identity/revision proof.
    const auto hash = KOReaderDocumentId::calculate(path);
    std::string_view encoded;
    if (!admitted(this) || !NativeEvidence::proof(hash, scan->row.title.data(), {}, proof_.data(), proof_.size(), encoded))
      break;
    // Capture owns bounded scope/sample metadata (~1 KiB), unsuitable for the
    // network task's stack. It exists only for this cold closed-file inspection.
    auto capture = makeUniqueNoThrow<reader::Capture>(*journal_);
    if (!capture) break;
    reader::Sample sample;
    sample.pageBegin = sample.pageEnd = pages_.count();
    if (capture->inspect(path, format, {identity, scope_.view(), encoded}, sample) != storage::JournalResult::Ok) break;
    storage::JournalEntry preparedEntry;
    auto prepared = makeUniqueNoThrow<reader::PreparedCapture>(scope_.view(), path);
    if (!prepared || journal_->read(capture->id(), preparedEntry, journalScratch_.get(), SyncOwner::ScratchBytes) !=
        storage::JournalResult::Ok || !prepared->save(preparedEntry.payload) || !drain()) break;
  }
  scan->source.close();
  return complete;
}
SyncWorkResult LiveSync::run() {
  if (!select()) return SyncWorkResult::Unavailable;
  auto producer = reader::capturedJournal();
  auto archive = makeUniqueNoThrow<storage::NativeArchive>(
      storage::PublishPaths{"/.booksync/reader.history", "/.booksync/reader.history.tmp", "/.booksync/reader.history.bak"},
      "/.booksync/reader-visit-");
  if (!producer || !archive || archive->preserve(*producer, journalScratch_.get(), SyncOwner::ScratchBytes) !=
      storage::JournalResult::Ok) return SyncWorkResult::Unavailable;
  if (request_.connect && !request_.connect()) return SyncWorkResult::Unavailable;
  if (!catalog() || !drain() || !delivery_->run([](void* self) { return static_cast<LiveSync*>(self)->drain(); }) ||
      !inspect() || !catalog()) return SyncWorkResult::Unavailable;
  return SyncWorkResult::Complete;
}
SyncWorkResult runLiveSync(LiveAdapter& adapter, Account& account, HttpPort& http, const HttpLogin& login,
                           const SyncWorkRequest& request, SyncPublication& publication) {
  // Optional worker metadata exceeds the small task-frame policy; scope, path
  // codecs and scratch live only for this admitted run and close before join.
  auto session = makeUniqueNoThrow<LiveSync>(account, adapter, http, login, request, publication);
  if (!session) {
    LOG_ERR("BSS", "Cannot allocate live sync session");
    return SyncWorkResult::Unavailable;
  }
  adapter.phaseContext_ = session.get();
  adapter.phaseCall_ = [](void* raw, const SyncWriterToken& token, const PhaseRequest& phase) {
    return static_cast<LiveSync*>(raw)->phase(token, phase);
  };
  const auto result = session->run();
  adapter.phaseCall_ = nullptr;
  adapter.phaseContext_ = nullptr;
  return result;
}
}  // namespace booksync::server
