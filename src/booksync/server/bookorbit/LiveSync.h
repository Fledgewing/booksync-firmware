// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CopyWorkspace.h"
#include "LiveAdapter.h"
#include "NativeEvidence.h"
#include "PhaseHttp.h"
#include "ReadOnlyCache.h"
#include "RefreshLedger.h"
#include "SyncScopes.h"
#include "booksync/interface/WidgetBuild.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/SourceFile.h"
#include "booksync/storage/SyncCheck.h"
namespace booksync::server {
SyncWorkResult runLiveSync(LiveAdapter&, Account&, HttpPort&, const HttpLogin&, const SyncWorkRequest&,
                           SyncPublication&);
// Sole admitted worker lifetime. No clients survive its enclosing session.
class NativeDelivery;
class MatchBindings;
class LiveSync final {
 public:
  LiveSync(Account&, LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, SyncPublication&);
  ~LiveSync();
  __attribute__((noinline)) SyncWorkResult run();
  static bool reserveBoot();
  static void releaseBoot();
  PhaseOutcome finish(const SyncWriterToken&, const FinishRequest&);
  PhaseOutcome phase(const SyncWriterToken&, const PhaseRequest&);

 private:
  struct NativeFrame;
  struct CatalogFrame;
  static CopyWorkspace<CatalogFrame>& bootCatalog();
  static CopyWorkspace<MatchBindings>& bootBindings();
  CopyWorkspace<CatalogFrame> catalogFrame_;
  CopyWorkspace<MatchBindings> bindings_;
  struct Paths {
    std::array<std::array<char, 192>, 3> text{};
    bool set(const char* prefix, std::string_view key, const char* suffix);
    storage::PublishPaths publicationPaths() const { return {text[0].data(), text[1].data(), text[2].data()}; }
  } scopePaths_, queuePaths_, authorityPaths_, inspectionPaths_;
#if BOOKSYNC_WIDGET_SYNC
  Paths checkPaths_;
  std::unique_ptr<storage::SyncCheck> check_;
#endif
  Account& account_;
  LiveAdapter& adapter_;
  HttpPort& http_;
  const HttpLogin& login_;
  const SyncWorkRequest& request_;
  SyncPublication& publication_;
  SyncScope scope_{};
  ReadOnlyCache memo_;
  RefreshLedger ledger_;  // Opt-in current-phase counters; no retained path/row data.
  std::array<char, 65> scopeKey_{}, sourceKey_{};
  // Run-owned non-DMA data: S3 uses PSRAM, C3 uses fallible internal RAM.
  CopyWorkspace<std::array<char, SyncOwner::ScratchBytes>> journalScratch_, statusScratch_;
  CopyWorkspace<std::array<char, storage::LifecycleJournal::MaxCheckpoint>> output_;
  CopyWorkspace<std::array<char, sizeof(CatalogMetadata) + alignof(CatalogMetadata)>> catalogScratch_;
  char* catalogBytes() { return catalogScratch_ ? catalogScratch_->data() : journalScratch_->data(); }
  size_t catalogCapacity() const { return catalogScratch_ ? catalogScratch_->size() : journalScratch_->size(); }
  __attribute__((noinline)) bool acquireCatalog(bool rebind);
  storage::PageJournal pages_{"/.booksync/pages"};
  std::unique_ptr<storage::LifecycleJournal> journal_;
  std::unique_ptr<NativeDelivery> delivery_;
  // Keep account-scope selection temporaries out of the network lifecycle frame.
  __attribute__((noinline)) bool select();
  bool nativeWorkspace();
  bool catalogClock(uint64_t&);
  uint64_t preparedClock_ = 0;
  bool clockPrepared_ = false, clockValid_ = false;
  bool deliverNative();
  bool nativeRecords_ = false, bindingsDirty_ = false;
  __attribute__((noinline)) bool catalog();
  __attribute__((noinline)) SyncWorkResult prepareCatalog();
  __attribute__((noinline)) SyncWorkResult preserveNative();
  __attribute__((noinline)) bool syncCopies(bool resumeOnly);
  __attribute__((noinline)) bool sweep();
  __attribute__((noinline)) bool backfill();
  __attribute__((noinline)) bool inspect();
  bool drain(bool inspection = false);
  bool pending_ = false, matchAbsent_ = false, network_ = false, tlsReserved_ = false, memoryFailed_ = false;
  __attribute__((noinline)) bool inspectSource(const char*, uint16_t, const storage::SourceIdentity&, std::string_view);
  bool freeze(const storage::JournalEntry&);
  __attribute__((noinline)) PhaseOutcome dispatch(const SyncWriterToken&, const PhaseRequest&, PhaseHttp&);
  static bool workerPermitted(void*);
  static bool issue(void*, std::array<uint8_t, 16>&);
};
}  // namespace booksync::server
