// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveSync.h"

#include <KOReaderDocumentId.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>

#include "DeltaRefresh.h"
#ifdef SIMULATOR
#include <cstdlib>
#endif
#include "AnnotationNativeSD.h"
#include "LiveBookStatus.h"
#include "MatchBindings.h"
#include "NativeDelivery.h"
#include "NativeProgress.h"
#include "NativeState.h"
#include "booksync/reader/Bridge.h"
#include "booksync/reader/PreparedCapture.h"
#include "booksync/services/SdIndexSource.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RefreshControl.h"
#include "booksync/storage/SourceAuthority.h"
#include "booksync/system/Memory.h"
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
}  // namespace
struct LiveSync::CatalogFrame {
  storage::ProjectionCheckpointScratch checkpointScratch;
  storage::ProjectionStore store;
  storage::ProjectionStore inventory;
  CatalogRow row{};
  storage::IndexRecord record{};
  union {
    CatalogCheckpoint checkpoint;
    DeltaWorkspace delta;
  };
  bool deltaActive = false;
  void useDelta() {
    if (!deltaActive) {
      ::new (static_cast<void*>(&delta)) DeltaWorkspace;
      deltaActive = true;
    }
  }
  void useBaseline() {
    if (deltaActive) {
      ::new (static_cast<void*>(&checkpoint)) CatalogCheckpoint;
      deltaActive = false;
    }
  }
  static_assert(std::is_trivially_destructible_v<CatalogCheckpoint> &&
                std::is_trivially_destructible_v<DeltaWorkspace>);

  storage::ProjectionStore* writing = nullptr;
  const SyncWorkRequest* request = nullptr;
  uint8_t pass = 0;
  bool metadata = false;
  uint64_t watermark = 0;
  uint32_t confirmedAt = 0;
  static void rejected(CatalogError error) {
    if (error == CatalogError::RestartRequired || error == CatalogError::Invalid)
      storage::RefreshControl::quarantine(false);  // Remote enumeration no longer accepts this stage.
  }
  static bool save(void* raw, const CatalogCheckpoint& cp) {
    auto& self = *static_cast<CatalogFrame*>(raw);
    if (self.metadata) self.checkpoint.updatedThrough = self.watermark;
    return self.writing && self.writing->checkpoint(self.checkpoint) && self.update(self.checkpoint);
  }
  bool update(const CatalogCheckpoint& cp) {
    auto& self = *this;
    if (self.request && self.request->progress) {
      self.request->progress->catalogSample(self.pass, self.metadata, cp.rows, cp.total,
                                            self.request->millis ? self.request->millis() : 0,
                                            self.store.index().count());
    }
    return self.request && self.request->progress
               ? storage::RefreshControl::progress(self.request->progress->read().percent)
               : true;
  }
  CatalogFrame(DeliveryTicket ticket, storage::ScopeView scope)
      : store(ticket.owner, ticket.epoch, scope, {}, &checkpointScratch),
        inventory(ticket.owner, ticket.epoch, scope, "inventory-v1", &checkpointScratch),
        checkpoint{} {
    store.retainReads();
    inventory.retainReads();
  }
  static_assert(sizeof(CatalogRow) + sizeof(storage::ProjectionStore) * 2 + sizeof(storage::IndexRecord) <= 32 * 1024);
  bool files(char* scratch, size_t capacity) { return inventory.mergeFiles(row, scratch, capacity); }
};
CopyWorkspace<LiveSync::CatalogFrame>& LiveSync::bootCatalog() {
  static CopyWorkspace<CatalogFrame> frame;
  return frame;
}
CopyWorkspace<MatchBindings>& LiveSync::bootBindings() {
  static CopyWorkspace<MatchBindings> binding;
  return binding;
}
bool LiveSync::reserveBoot() {
  static_assert(sizeof(CatalogFrame) <= 32 * 1024);
#if !FREEINK_FB_PSRAM
  // C3 parks its framebuffer and completes radio startup before reserving the
  // large catalog owners. Holding both during radio initialization violates
  // the internal floor; prepareCatalog checks the post-radio budget instead.
  return true;
#else
  // One early reservation of the exact runtime owners. Scope is installed in
  // place by the admitted worker; constructors never decode or allocate.
  if (!bootCatalog().init(DeliveryTicket{}, storage::ScopeView{}) ||
      !bootBindings().init(storage::ScopeView{}, workerPermitted, nullptr)) {
    releaseBoot();
    LOG_ERR("BSC", "Early catalog reserve unavailable");
    return false;
  }
  return true;
#endif
}
void LiveSync::releaseBoot() {
  bootBindings().reset();
  bootCatalog().reset();
}
LiveSync::LiveSync(Account& account, LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                   const SyncWorkRequest& request, SyncPublication& publication)
    : account_(account), adapter_(adapter), http_(http), login_(login), request_(request), publication_(publication) {}
LiveSync::~LiveSync() {
  storage::RefreshControl::change(0, storage::RefreshControl::Worker | storage::RefreshControl::Decode);
  http_.release();
  if (tlsReserved_) {
    // Arena outlives SDK control objects and every connection-owned allocation.
    releaseSyncTls();
  }
  ledger_.finish();
}
bool LiveSync::Paths::set(const char* prefix, std::string_view key, const char* suffix) {
  const auto n = std::snprintf(text[0].data(), text[0].size(), "%s%.*s%s", prefix, int(key.size()), key.data(), suffix);
  if (n <= 0 || size_t(n) + 4 >= text[0].size()) return false;
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(text[i].data(), text[i].size(), "%s%s", text[0].data(), i == 1 ? ".tmp" : ".bak");
  return Storage.exists("/.booksync") || Storage.mkdir("/.booksync");
}
bool LiveSync::workerPermitted(void* raw) {
  auto& self = *static_cast<LiveSync*>(raw);
  const auto current = self.account_.snapshot();
  return (!self.network_ || self.http_.sessionPermitted()) && self.request_.permitted && self.request_.permitted() &&
         current.syncReady && same(current.ticket, self.request_.owner) && current.syncOwner == self.login_.owner;
}
bool LiveSync::issue(void* raw, std::array<uint8_t, 16>& id) {
  auto& self = *static_cast<LiveSync*>(raw);
  if (!workerPermitted(raw) || !self.request_.entropy ||
      !self.request_.entropy(id.data(), id.size(), self.request_.context))
    return false;
  id[6] = (id[6] & 15) | 64;
  id[8] = (id[8] & 63) | 128;
  return true;
}
bool LiveSync::select() {
  storage::Revision lookup;
  // Lookup is routing only. UUIDs come exclusively from independent entropy.
  // Secret rotation retains account scope; another origin/user never borrows it.
  if (!workerPermitted(this) || !storage::SourceFile::lookupDigest(
                                    {"BookSync sync connector v1", login_.origin.data(), login_.user.data()}, lookup))
    return false;
  hex(lookup, scopeKey_);
  if (!scopePaths_.set("/.booksync/scope-", scopeKey_.data(), ".authority")) return false;
  SyncScopes scopes(scopePaths_.publicationPaths());
  if (!scopes.select(lookup.bytes, request_.entropy, request_.context, scope_)) return false;
  std::snprintf(publication_.server.data(), publication_.server.size(), "%s", scope_.server.data());
  std::snprintf(publication_.account.data(), publication_.account.size(), "%s", scope_.account.data());
#if BOOKSYNC_WIDGET_SYNC
  if (checkPaths_.set("/.booksync/check-", scopeKey_.data(), ".record")) {
    check_ = makeUniqueNoThrow<storage::SyncCheck>(checkPaths_.publicationPaths(), scope_.scopeTokens());
    if (check_) check_->load(publication_.lastCheckUtc);
  }
#endif
  std::array<uint8_t, 16> runId{};
  if (!request_.entropy(runId.data(), runId.size(), request_.context)) return false;
  memo_.begin(scope_.scopeTokens(), runId);
  if (!queuePaths_.set("/.booksync/queue-", scopeKey_.data(), ".journal")) return false;
  journal_ = makeUniqueNoThrow<storage::LifecycleJournal>(queuePaths_.publicationPaths());
  journalScratch_.init();
  if (!journal_ || !journalScratch_) {
    memoryFailed_ = true;
    LOG_ERR("BSS", "Cannot allocate bounded sync journal owner");
    return false;
  }
  if (journal_->recover() != storage::JournalResult::Ok || pages_.recover() != storage::JournalResult::Ok) return false;
  return true;
}
bool LiveSync::catalogClock(uint64_t& out) {
  if (!clockPrepared_) return adapter_.readCatalogClock(out);
  clockPrepared_ = false;
  out = preparedClock_;
  return clockValid_;
}
bool LiveSync::nativeWorkspace() {
  if (!statusScratch_) statusScratch_.init();
  if (!output_) output_.init();
  if (!delivery_)
    delivery_ = makeUniqueNoThrow<NativeDelivery>(scope_.scopeTokens(), *journal_, pages_, workerPermitted, this);
  if (!statusScratch_ || !output_ || !delivery_) {
    memoryFailed_ = true;
    LOG_ERR("BSS", "Cannot allocate bounded native phase owner");
    return false;
  }
  return true;
}
bool LiveSync::deliverNative() {
  if (!nativeRecords_) return true;
  return nativeWorkspace() && delivery_->run([](void* self) { return static_cast<LiveSync*>(self)->drain(); });
}
bool LiveSync::catalog() {
  // Native callbacks have returned before each catalog pass. Their buffers do
  // not overlap catalog paging, so return them before the next HTTP request.
  delivery_.reset();
  statusScratch_.reset();
  output_.reset();
  auto* frame = catalogFrame_.get();
  if (!frame || !workerPermitted(this)) return false;
  // One incoming snapshot per quiet run. Later local delivery passes only
  // rebuild it when this run actually changed bound state/paths.
  const bool rebind = bindingsDirty_ || (adapter_.copies_ && adapter_.copies_->bindingsChanged());
  const bool remoteChanged = frame->confirmedAt != publication_.confirmedChanges;
  if (frame->pass && !rebind && !remoteChanged) return true;
  frame->confirmedAt = publication_.confirmedChanges;
  // Directory enumeration opens child handles. Retire both catalog leases
  // before rebuilding absence hints, preserving one reader per SD path.
  frame->store.retainReads(false);
  frame->inventory.retainReads(false);
  const bool hints = bindings_ && bindings_->prepareRegistryHints();
  frame->store.retainReads();
  frame->inventory.retainReads();
  if (!hints) return false;
  // An exact empty registry needs no full lifecycle decoder during paging.
  // Return that owner before HTTP allocations, retaining only metadata merge
  // scratch. Restore it before any native/copy phase can consume the journal.
  const bool unbound = bindings_->registryKnownEmpty();
  if (unbound) {
    journalScratch_.reset();
    if (!catalogScratch_.init()) {
      memoryFailed_ = true;
      LOG_ERR("BSC", "Catalog metadata scratch unavailable");
      return false;
    }
  }
  const bool result = acquireCatalog(rebind);
  http_.release();  // End the catalog burst before native work/trust ownership changes.
  catalogScratch_.reset();
  if (unbound && !journalScratch_.init()) {
    memoryFailed_ = true;
    LOG_ERR("BSC", "Native journal scratch unavailable after catalog");
    return false;
  }
  return result;
}
bool LiveSync::acquireCatalog(bool rebind) {
  auto* frame = catalogFrame_.get();
  const storage::ResumeObserver resume{this, [](void* raw, uint32_t done, uint32_t total) {
                                         auto& self = *static_cast<LiveSync*>(raw);
                                         if (!workerPermitted(raw)) return false;
                                         if (self.request_.progress) {
                                           const auto old = self.request_.progress->read();
                                           self.request_.progress->sample(
                                               RefreshStep::Preparing, done, total, old.percent,
                                               self.request_.millis ? self.request_.millis() : 0);
                                         }
#if defined(ARDUINO) && !defined(SIMULATOR)
                                         // Yield between rows so input/render and sleep cancellation
                                         // are serviced even during a CPU-heavy saved-prefix check.
                                         if (!(done % 32)) delay(1);
#endif
                                         return workerPermitted(raw);
                                       }};
  if (!request_.startOver) {
    struct Port final : DeltaPort {
      LiveSync& owner;
      explicit Port(LiveSync& o) : owner(o) {}
      bool permitted() override { return workerPermitted(&owner); }
      bool clock(uint64_t& out) override { return owner.catalogClock(out); }
      uint32_t milliseconds() const override { return owner.request_.millis ? owner.request_.millis() : 0; }
      bool start(CatalogRequest request) override { return owner.adapter_.startCatalogFeed(request); }
      bool bind(const CatalogRow& row, storage::IndexRecord& record) override {
        return owner.bindings_->bind(row, record, owner.catalogBytes(), owner.catalogCapacity());
      }
      void progress(unsigned phase, uint32_t done, uint32_t total) override {
        const auto pass = owner.catalogFrame_->pass;
        owner.ledger_.phase(phase == 3 ? 12 + pass : (pass == 0 ? 1 : pass == 1 ? 5 : 8) + (phase == 2));
        if (owner.request_.progress)
          owner.request_.progress->sample(phase == 1 ? RefreshStep::Inventory : RefreshStep::Metadata, done, total,
                                          uint8_t(phase == 1   ? 5 + done * 15 / std::max<uint32_t>(1, total)
                                                  : phase == 2 ? 20 + done * 25 / std::max<uint32_t>(1, total)
                                                               : 45 + done * 24 / std::max<uint32_t>(1, total)),
                                          owner.request_.millis ? owner.request_.millis() : 0);
      }
    } port{*this};
    auto* source = adapter_.catalogSource();
    if (!source) return false;
    ledger_.phase(frame->pass ? 5 : 1);
    frame->useDelta();
    DeltaRefresh delta(frame->store, frame->inventory, *source, port, frame->delta, frame->row, frame->record,
                       catalogBytes(), catalogCapacity());
    const auto result = delta.run(request_.device, rebind);
    if (result != DeltaResult::BaselineNeeded) {
      if (result == DeltaResult::Complete) {
        ++frame->pass;
        bindingsDirty_ = false;
        publication_.catalog = true;
        if (adapter_.copies_) adapter_.copies_->bindingsAdopted();
        adapter_.refreshCatalogAchievements();
      }
      return result == DeltaResult::Complete;
    }
  }
  frame->useBaseline();
  frame->watermark = 0;
  // Read server time before acquisition. A completed run never skips edits
  // which occurred while it was enumerating. Missing server time keeps a full
  // baseline usable but cannot mint a delta checkpoint.
  (void)catalogClock(frame->watermark);
  // A failed clock request closes SyncHttp's session. Do not validate a saved
  // multi-thousand-row checkpoint after that terminal transport failure.
  if (!workerPermitted(this)) return false;
  frame->writing = &frame->inventory;
  frame->request = &request_;
  frame->metadata = false;
  ledger_.phase(frame->pass == 0 ? 1 : frame->pass == 1 ? 5 : 8);
  if (!frame->inventory.beginResume(frame->checkpoint, frame->row, resume) || !frame->update(frame->checkpoint) ||
      !adapter_.resumeCatalog(request_.device, CatalogFeed::Inventory, frame->checkpoint, CatalogFrame::save, frame))
    return false;
  auto* source = adapter_.catalogSource();
  if (!source) return false;
  bool inventoryComplete = false;
  while (workerPermitted(this)) {
    const auto step = source->next(frame->row);
    if (step == CatalogStep::Error) break;
    if (step == CatalogStep::End) {
      inventoryComplete = !frame->inventory.pending() || frame->inventory.commit();
      break;
    }
    frame->record = {};
    frame->record.title = frame->row.title;
    frame->record.titleTruncated = frame->row.titleTruncated;
    if (!frame->inventory.append(frame->row, frame->record) || !source->checkpoint()) break;
  }
  frame->rejected(source->error());
  source->cancel();
  frame->inventory.cancel();
  if (!inventoryComplete || !workerPermitted(this)) return false;
  frame->writing = &frame->store;
  frame->metadata = true;
  ledger_.phase(frame->pass == 0 ? 2 : frame->pass == 1 ? 6 : 9);
  if (!frame->store.beginResume(frame->checkpoint, frame->row, resume) || !frame->update(frame->checkpoint) || !([&] {
        if (frame->checkpoint.rows &&
            (!frame->checkpoint.updatedThrough || frame->checkpoint.updatedThrough < frame->watermark))
          frame->watermark = frame->checkpoint.updatedThrough;
        return adapter_.resumeCatalog(request_.device, CatalogFeed::Metadata, frame->checkpoint, CatalogFrame::save,
                                      frame);
      })())
    return false;
  auto* bindings = bindings_.get();
  if (!bindings) return false;
  bool committed = false;
  while (workerPermitted(this)) {
    const auto step = source->next(frame->row);
    if (step == CatalogStep::Error) break;
    if (step == CatalogStep::End) {
      auto totals = source->totals();
      totals.updatedThrough = frame->watermark;
      committed = !frame->store.pending() || frame->store.commit(totals);
      break;
    }
    frame->record = {};
    frame->record.title = frame->row.title;
    frame->record.titleTruncated = frame->row.titleTruncated;
    if (!frame->files(catalogBytes(), catalogCapacity()) ||
        !bindings->bind(frame->row, frame->record, catalogBytes(), catalogCapacity()) ||
        !frame->store.append(frame->row, frame->record) || !source->checkpoint())
      break;
  }
  const auto error = source->error();
  source->cancel();
  frame->store.cancel();
  frame->rejected(error);
  if (committed) committed = frame->store.retireStage() && frame->inventory.retireStage();
  if (committed) {
    bindingsDirty_ = false;
    if (adapter_.copies_) adapter_.copies_->bindingsAdopted();
    ++frame->pass;
    adapter_.refreshCatalogAchievements();
  }
  publication_.catalog = committed;
  return committed;
}
bool LiveSync::drain(bool inspection) {
  if (!workerPermitted(this)) return false;
  if (!journal_->pending()) return true;
  if (!nativeWorkspace()) return false;
  // Bounded reused metadata keeps a blocked book ordered while other books
  // progress. No queued capture is evicted or acknowledged to bypass it.
  struct Walk {
    std::array<storage::BookId, 64> blocked{};
    reader::OpenCapture opened{};
    size_t count = 0;
    uint64_t after = 0;
  };
  // Cold CPU-only native metadata must not compete with Tailnet packet RAM on
  // S3. C3 retains the same fallible internal owner and allocation lifetime.
  CopyWorkspace<Walk> walk;
  walk.init();
  if (!walk || journal_->limits().entries > walk->blocked.size()) {
    LOG_ERR("BSS", "Bounded queue walk unavailable");
    return false;
  }
  // Inspection records are local preparation, never outgoing delivery proof.
  auto* confirmed = inspection ? nullptr : &publication_.confirmedChanges;
  SyncObserver observer = [](SyncCheckpoint point, uint64_t, unsigned phase, void* context) {
    auto* count = static_cast<uint32_t*>(context);
    if (count && point == SyncCheckpoint::Finished && *count != UINT32_MAX) ++*count;
#ifdef SIMULATOR
    const auto* requested = std::getenv("BOOKSYNC_LIBRARY_SYNC_PHASE_CUT");
    if (!requested) return;
    char actual[32];
    const char* stage = point == SyncCheckpoint::AckStored        ? "ack"
                        : point == SyncCheckpoint::RemoteReturned ? "return"
                                                                  : "other";
    std::snprintf(actual, sizeof(actual), "%s-%u", stage, phase);
    if (!std::strcmp(requested, actual)) {
      std::fflush(nullptr);
      std::_Exit(86);
    }
#else
    (void)phase;
#endif
  };
  auto* source = adapter_.bookStatusSource();
  struct Proof final : FinishPositionProof {
    BookStatusSource* source;
    storage::ScopeView scope;
    Proof(BookStatusSource* source, storage::ScopeView scope) : source(source), scope(scope) {}
    bool delivered(const storage::JournalEntry& entry) const override {
      return source && source->positionDelivered(scope, entry);
    }
  } proof(source, scope_.scopeTokens());
  Finish finish(*journal_, proof, statusScratch_->data(), SyncOwner::ScratchBytes);
  SyncOwner owner(*journal_, adapter_, scope_.server.data(), scope_.account.data(), journalScratch_->data(),
                  SyncOwner::ScratchBytes, observer, confirmed, &finish);
  if (owner.activate() != SyncResult::Ready) return false;
  while (workerPermitted(this)) {
    uint64_t id = 0;
    const auto next = journal_->next(scope_.server.data(), scope_.account.data(), walk->after, id);
    if (next == storage::JournalResult::NotFound) return true;
    storage::JournalEntry entry;
    if (next != storage::JournalResult::Ok ||
        journal_->read(id, entry, journalScratch_->data(), SyncOwner::ScratchBytes) != storage::JournalResult::Ok)
      return false;
    const bool statusEntry = Finish::recognizes(entry.payload);
    const bool positionEntry = isBookPosition(entry.payload);
    if (statusEntry && Finish::settled(entry)) {
      walk->after = id;
      continue;
    }
    storage::BookId book;
    if (statusEntry || positionEntry) {
      if (!bookStatusIdentity(entry, *journal_, statusScratch_->data(), SyncOwner::ScratchBytes, book)) return false;
    } else {
      if (!reader::Capture::decodeOpen(entry.payload, walk->opened) || !walk->opened.bound ||
          walk->opened.binding.scope != scope_.scopeTokens())
        return false;
      book = walk->opened.binding.source.book;
    }
    if (std::find(walk->blocked.begin(), walk->blocked.begin() + walk->count, book) !=
        walk->blocked.begin() + walk->count) {
      walk->after = id;
      continue;
    }
    if (!statusEntry && !positionEntry && entry.acknowledged == 1 && entry.checkpoint.substr(0, 4) == "BSM1") {
      auto bindings = makeUniqueNoThrow<MatchBindings>(scope_.scopeTokens(), workerPermitted, this);
      auto scratch = makeUniqueNoThrow<char[]>(SyncOwner::ScratchBytes);
      if (!bindings || !scratch || !bindings->remember(entry, scratch.get(), SyncOwner::ScratchBytes)) return false;
    }
    if (!statusEntry && !positionEntry && !entry.acknowledged && !entry.attempting && !freeze(entry)) {
      if (inspection) pending_ = true;
      walk->blocked[walk->count++] = book;
      walk->after = id;
      continue;
    }
    if (!statusEntry && !positionEntry && entry.acknowledged == storage::LifecycleJournal::AllPhases &&
        !delivery_->beforeFinish(entry))
      return false;
    const auto acknowledged = entry.acknowledged;
    matchAbsent_ = false;
    const auto result = owner.stepAfter(walk->after);
    if (result == SyncResult::Unavailable || result == SyncResult::Uncertain) {
      if (inspection && (acknowledged || !matchAbsent_)) pending_ = true;
      walk->blocked[walk->count++] = book;
      walk->after = id;
      continue;
    }
    if (result != SyncResult::Advanced && result != SyncResult::Completed) return false;
  }
  return false;
}
bool LiveSync::inspect() {
  struct Scan {
    SdIndexSource source;
    storage::IndexRecord row{};
    storage::SourceFile probe;
    storage::Revision revision, route;
    storage::SourceIdentity identity;
    // Inspection-only proof belongs to this existing fallible scan owner, not
    // the catalog lifetime or the small worker task stack.
    std::array<char, 1064> proof{};
    explicit Scan(LiveSync* owner) : probe(workerPermitted, owner) {}
  };
  CopyWorkspace<Scan> scan;
  scan.init(this);
  if (!scan || !scan->source.start()) return false;
  auto source = scan->source.source();
  bool complete = false;
  for (uint32_t seen = 0; workerPermitted(this) && seen < storage::Index::MaxBooks;) {
    const auto step = source.next(source.context, scan->row);
    if (step == ScanStep::End) {
      complete = true;
      break;
    }
    if (step == ScanStep::Error) break;
    if (step != ScanStep::Record) continue;
    ++seen;
    const char* path = scan->row.path.data();
    const char* extension = std::strrchr(path, '.');
    if (!extension) continue;
    const uint16_t format = !strcasecmp(extension, ".epub") ? 1 : !strcasecmp(extension, ".txt") ? 3 : 2;
    if (!scan->probe.fingerprint(path, scan->revision) ||
        !storage::SourceFile::lookupDigest(
            {scope_.server.data(),
             scope_.account.data(),
             path,
             {reinterpret_cast<const char*>(scan->revision.bytes.data()), scan->revision.bytes.size()}},
            scan->route))
      break;
    hex(scan->route, sourceKey_);
    if (!authorityPaths_.set("/.booksync/source-", sourceKey_.data(), ".authority")) break;
    auto authority = makeUniqueNoThrow<storage::SourceAuthority>(authorityPaths_.publicationPaths());
    if (!authority ||
        !authority->issue(scope_.scopeTokens(), scan->revision, request_.entropy, request_.context, scan->identity))
      break;
    // Partial MD5 is private protocol evidence only; the full SHA and independent
    // UUID authority above remain the sole local identity/revision proof.
    const auto hash = KOReaderDocumentId::calculate(path);
    std::string_view encoded;
    if (!workerPermitted(this) ||
        !NativeEvidence::proof(hash, scan->row.title.data(), {}, scan->proof.data(), scan->proof.size(), encoded))
      break;
    if (!inspectSource(path, format, scan->identity, encoded)) break;
  }
  scan->source.close();
  return complete;
}
bool LiveSync::inspectSource(const char* path, uint16_t format, const storage::SourceIdentity& identity,
                             std::string_view proof) {
  if (!inspectionPaths_.set("/.booksync/inspection-", sourceKey_.data(), ".journal")) return false;
  auto candidate = makeUniqueNoThrow<storage::LifecycleJournal>(inspectionPaths_.publicationPaths(),
                                                                storage::JournalLimits{16384, 1});
  if (!candidate || candidate->recover() != storage::JournalResult::Ok) return false;
  struct Inspection {
    // BSO2/3 header + path + two scopes + proof; reuse across the owner call.
    std::array<char, 80 + 1024 + 2 * 128 + 1152> payload{};
    storage::JournalEntry entry;
    reader::OpenCapture opened;
    reader::Sample sample;
  };
  CopyWorkspace<Inspection> inspection;
  inspection.init();
  if (!inspection) {
    LOG_ERR("BSS", "Cold source capture workspace unavailable");
    return false;
  }
  // Never let a fresh inspection bypass uncertain native work for this book.
  uint64_t queued = 0;
  storage::JournalResult next;
  while ((next = journal_->next(scope_.server.data(), scope_.account.data(), queued, queued)) ==
         storage::JournalResult::Ok) {
    if (journal_->read(queued, inspection->entry, journalScratch_->data(), SyncOwner::ScratchBytes) !=
        storage::JournalResult::Ok)
      return false;
    if (Finish::recognizes(inspection->entry.payload) || isBookPosition(inspection->entry.payload)) {
      if (!nativeWorkspace()) return false;
      if (Finish::settled(inspection->entry)) continue;
      storage::BookId statusBook;
      if (!bookStatusIdentity(inspection->entry, *journal_, statusScratch_->data(), SyncOwner::ScratchBytes,
                              statusBook))
        return false;
      if (statusBook == identity.book) return true;
    } else {
      if (!reader::Capture::decodeOpen(inspection->entry.payload, inspection->opened)) return false;
      if (inspection->opened.binding.source.book == identity.book) return true;
    }
  }
  if (next != storage::JournalResult::NotFound) return false;
  // Each exact closed source owns one durable inspection envelope. An unmatched
  // local book cannot fill or block the shared native delivery queue.
  struct Restore {
    std::unique_ptr<storage::LifecycleJournal>& selected;
    std::unique_ptr<storage::LifecycleJournal> original;
    ~Restore() { selected = std::move(original); }
  } restore{journal_, std::move(journal_)};
  journal_ = std::move(candidate);
  if (!journal_->pending()) {
    auto capture = makeUniqueNoThrow<reader::Capture>(*journal_);
    if (!capture) return false;
    inspection->sample.pageBegin = inspection->sample.pageEnd = pages_.count();
    if (capture->inspect(path, format, {identity, scope_.scopeTokens(), proof}, inspection->sample) !=
        storage::JournalResult::Ok)
      return false;
  }
  uint64_t id = 0;
  if (journal_->next(scope_.server.data(), scope_.account.data(), 0, id) != storage::JournalResult::Ok ||
      journal_->read(id, inspection->entry, journalScratch_->data(), SyncOwner::ScratchBytes) !=
          storage::JournalResult::Ok ||
      !reader::Capture::decodeOpen(inspection->entry.payload, inspection->opened) || !inspection->opened.inspection ||
      inspection->opened.path != path || inspection->opened.format != format ||
      inspection->opened.binding.scope != scope_.scopeTokens() || inspection->opened.binding.source != identity)
    return false;
  const auto size = inspection->entry.payload.size();
  if (size > inspection->payload.size()) return false;
  std::memcpy(inspection->payload.data(), inspection->entry.payload.data(), size);
  if (!drain(true)) return false;
  if (journal_->pending()) return true;  // Exact attempt/capture remains available for later reconciliation.
  bindingsDirty_ = true;  // A newly inspected local source can now bind to an existing catalog alias.
  CopyWorkspace<reader::PreparedCapture> prepared;
  prepared.init(scope_.scopeTokens(), path);
  return prepared && prepared->save({inspection->payload.data(), size});
}
SyncWorkResult LiveSync::prepareCatalog() {
#if !FREEINK_FB_PSRAM
  const auto available = memorySnapshot();
  // Include the two fallible SD read blocks and allocator overhead. Fail before
  // any BookOrbit request rather than borrowing the required heap floors.
  constexpr size_t owners = sizeof(CatalogFrame) + sizeof(MatchBindings) + 2 * 512 + 256;
  if (available.internalFree < owners + 32768 || available.internalLargest < sizeof(CatalogFrame) + 16384) {
    LOG_ERR("BSC", "Catalog owner budget unavailable: free=%u largest=%u needed=%u", unsigned(available.internalFree),
            unsigned(available.internalLargest), unsigned(owners + 32768));
    return SyncWorkResult::Memory;
  }
#endif
  // <32 KiB catalog frame plus bounded receipt workspace, held once for all
  // three passes. Too large for the worker stack. S3 reserves PSRAM before
  // networking; C3 reserves fallible released-display RAM after radio startup,
  // before any BookOrbit request, to avoid that transient allocation peak.
  const bool earlyCatalog = bool(bootCatalog()), earlyBinding = bool(bootBindings());
  if (earlyCatalog) catalogFrame_.swap(bootCatalog());
  if (earlyBinding) bindings_.swap(bootBindings());
  if (!(earlyCatalog ? catalogFrame_.reconstruct(request_.owner, scope_.scopeTokens())
                     : catalogFrame_.init(request_.owner, scope_.scopeTokens())) ||
      !(earlyBinding ? bindings_.reconstruct(scope_.scopeTokens(), workerPermitted, this)
                     : bindings_.init(scope_.scopeTokens(), workerPermitted, this))) {
    LOG_ERR("BSC", "Cannot reserve catalog workspaces before networking");
    return SyncWorkResult::Memory;
  }
  bindings_->enableRegistryHints();
  if (!bindings_->prepareRegistryHints()) return SyncWorkResult::Unavailable;
  const auto recovery = storage::RefreshControl::flags();
  if (recovery & (storage::RefreshControl::Quarantine | storage::RefreshControl::Active)) {
    if (!request_.startOver || !storage::RefreshControl::mayRepair(catalogFrame_->store.cacheNamespace(),
                                                                   catalogFrame_->inventory.cacheNamespace()))
      return SyncWorkResult::Quarantined;
    const bool active = recovery & storage::RefreshControl::Active;
    if (!catalogFrame_->inventory.discardStage(active) || !catalogFrame_->store.discardStage(active) ||
        !storage::RefreshControl::change(0, storage::RefreshControl::Quarantine | storage::RefreshControl::Active))
      return SyncWorkResult::Unavailable;
  }
  if (!storage::RefreshControl::change(storage::RefreshControl::Worker)) return SyncWorkResult::Unavailable;
  return SyncWorkResult::Complete;
}
SyncWorkResult LiveSync::preserveNative() {
  auto producer = reader::capturedJournal();
  auto archive = makeUniqueNoThrow<storage::NativeArchive>(
      storage::PublishPaths{"/.booksync/reader.history", "/.booksync/reader.history.tmp",
                            "/.booksync/reader.history.bak"},
      "/.booksync/reader-visit-");
  if (!producer || !archive) {
    LOG_ERR("BSS", "Sync archive owner unavailable");
    return SyncWorkResult::Memory;
  }
  if (archive->preserve(*producer, journalScratch_->data(), SyncOwner::ScratchBytes) != storage::JournalResult::Ok)
    return SyncWorkResult::Unavailable;
  nativeRecords_ = archive->count() || producer->pending();
  archive.reset();  // Preserve/count is complete; catalog does not need this owner.
  if (!backfill()) return SyncWorkResult::Unavailable;
  return SyncWorkResult::Complete;
}
bool LiveSync::syncCopies(bool resumeOnly) {
  if (!adapter_.copies_) return true;
  CopyBorrow borrow{catalogFrame_->store, *bindings_, catalogFrame_->row, catalogFrame_->record, *journalScratch_};
  return adapter_.copies_->runBorrowed(adapter_, http_, login_, request_, scope_.scopeTokens(), resumeOnly, borrow);
}
SyncWorkResult LiveSync::run() {
  ledger_.begin();
  // A plaintext server cannot use this arena (redirects are not followed).
  // Return any early-boot TLS reserve before allocating the catalog owner.
  const bool needsTls = login_.usesTls();
  if (!needsTls && !releaseSyncTls()) return SyncWorkResult::Memory;
  if (!select()) return memoryFailed_ ? SyncWorkResult::Memory : SyncWorkResult::Unavailable;
  reportMemory("sync selected");
  bool readOnlyProfile = false;
#if BOOKSYNC_REFRESH_PROFILE
  // Emulator-only measurement on a disposable card. This flag has no UI or
  // production behavior and cannot upload native captures to a real account.
  readOnlyProfile = Storage.exists("/.booksync/profile-delta-readonly");
#endif
  if (!readOnlyProfile) {
    const auto preserved = preserveNative();
    if (preserved != SyncWorkResult::Complete) return preserved;
  }
#if FREEINK_FB_PSRAM
  const auto prepared = prepareCatalog();
  if (prepared != SyncWorkResult::Complete) return prepared;
#endif
  if (needsTls && !reserveSyncTls()) return SyncWorkResult::Memory;
  tlsReserved_ = needsTls;
  reportMemory("sync catalog");
  if (request_.progress) {
    storage::RefreshControl::flags();
    request_.progress->seed(storage::RefreshControl::highWater);
  }
  network_ = true;
  if (!workerPermitted(this)) return SyncWorkResult::Unavailable;
  if (request_.connect && !request_.connect()) return SyncWorkResult::Unreachable;
  reportMemory("sync network");
#if !FREEINK_FB_PSRAM
  // Read the acquisition clock and warm network control state before the
  // large temporary catalog owner. TCP control state must not divide the
  // framebuffer extent once those owners are returned at teardown.
  clockValid_ = adapter_.readCatalogClock(preparedClock_);
  clockPrepared_ = true;
  const auto prepared = prepareCatalog();
  if (prepared != SyncWorkResult::Complete) return prepared;
#endif
  if (readOnlyProfile) {
    if (!catalog()) return SyncWorkResult::Unavailable;
    if (request_.progress)
      request_.progress->finishRefresh(catalogFrame_->store.index().count(), request_.millis ? request_.millis() : 0);
    return SyncWorkResult::Complete;
  }
  // Resume/link a published copy before inspection can issue identity for its
  // new revision. Account-scoped native captures remain untouched on failure.
  if (!syncCopies(true)) return SyncWorkResult::Unavailable;
  if (!catalog())
    return storage::RefreshControl::flags() & storage::RefreshControl::Quarantine ? SyncWorkResult::Quarantined
                                                                                  : SyncWorkResult::Unavailable;
  if (request_.progress)
    request_.progress->sample(RefreshStep::Reading, 0, 0, 70, request_.millis ? request_.millis() : 0);
  ledger_.phase(3);
  const bool firstSweep = sweep();
  if (!workerPermitted(this)) return SyncWorkResult::Unavailable;
  ledger_.phase(4);
  if (!drain() || !deliverNative() || !inspect() || !catalog())
    return storage::RefreshControl::flags() & storage::RefreshControl::Quarantine ? SyncWorkResult::Quarantined
                                                                                  : SyncWorkResult::Unavailable;
  ledger_.phase(7);
  if (!syncCopies(false) || !catalog())
    return storage::RefreshControl::flags() & storage::RefreshControl::Quarantine ? SyncWorkResult::Quarantined
                                                                                  : SyncWorkResult::Unavailable;
  if (request_.progress) {
    const auto old = request_.progress->read();
    request_.progress->sample(RefreshStep::Finishing, old.done, old.total, 99, request_.millis ? request_.millis() : 0);
  }
  ledger_.phase(10);
  if (!sweep()) return SyncWorkResult::Unavailable;
  if (!firstSweep || pending_ || journal_->pending()) return SyncWorkResult::Unavailable;
  ledger_.phase(11);
#if BOOKSYNC_WIDGET_SYNC
  const auto now = request_.wallClock ? request_.wallClock() : 0;
  if (now && check_ && check_->save(now)) publication_.lastCheckUtc = now;
#endif
  if (!storage::RefreshControl::finishProgress()) return SyncWorkResult::Unavailable;
  if (request_.progress)
    request_.progress->finishRefresh(catalogFrame_->store.index().count(), request_.millis ? request_.millis() : 0);
  return SyncWorkResult::Complete;
}
SyncWorkResult runLiveSync(LiveAdapter& adapter, Account& account, HttpPort& http, const HttpLogin& login,
                           const SyncWorkRequest& request, SyncPublication& publication) {
  // Optional worker metadata exceeds the small task-frame policy; scope, path
  // codecs and scratch live only for this admitted run and close before join.
  CopyWorkspace<LiveSync> session(account, adapter, http, login, request, publication);
  if (!session) {
    LOG_ERR("BSS", "Cannot allocate live sync session");
    return SyncWorkResult::Memory;
  }
  adapter.phaseContext_ = session.get();
  adapter.finishCall_ = [](void* raw, const SyncWriterToken& token, const FinishRequest& request) {
    return static_cast<LiveSync*>(raw)->finish(token, request);
  };
  adapter.phaseCall_ = [](void* raw, const SyncWriterToken& token, const PhaseRequest& phase) {
    return static_cast<LiveSync*>(raw)->phase(token, phase);
  };
  const auto result = session->run();
  adapter.finishCall_ = nullptr;
  adapter.phaseCall_ = nullptr;
  adapter.phaseContext_ = nullptr;
  return result;
}
}  // namespace booksync::server

namespace booksync {
bool reserveRefreshWorkspaces() { return server::LiveSync::reserveBoot(); }
void releaseRefreshWorkspaces() { server::LiveSync::releaseBoot(); }
}  // namespace booksync
