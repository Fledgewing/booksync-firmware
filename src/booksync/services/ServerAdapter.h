#pragma once

#include "Acquisition.h"
#include "SyncWork.h"
#include "booksync/interface/Capabilities.h"
#include "booksync/interface/Commands.h"
#include "booksync/interface/Connections.h"
#include "booksync/interface/Models.h"
#include "booksync/services/AuthAdapter.h"
#include "booksync/storage/LifecycleJournal.h"

namespace booksync {
class AccountSignInAdapter;
class SyncOwner;
struct FinishRequest;
class CatalogSource;
class BookStatusSource;
struct CatalogRow;
namespace storage {
struct IndexRecord;
}
class DownloadSource;
struct RemoteReadingStats;
struct ReadingForecast;
struct AchievementSummary;
// Only the serial owner can mint this capability. No public/default constructor,
// copying or moving; adapter writes must require the live owner's borrowed token.
class SyncWriterToken final {
  friend class SyncOwner;
  SyncWriterToken() = default;

 public:
  SyncWriterToken(const SyncWriterToken&) = delete;
  SyncWriterToken& operator=(const SyncWriterToken&) = delete;
};

enum class PhaseOutcome : uint8_t { Confirmed, Uncertain, Unavailable, Checkpointed, NotCommitted };
struct PhaseRequest {
  const storage::JournalEntry& entry;
  storage::LifecyclePhase phase;
  bool reconcile;  // Prior attempt may have committed. Never blindly replay.
  // Optional adapter-owned bounded output, borrowed through acknowledge(). The
  // owner consumes it on Confirmed or Checkpointed. Checkpointed persists an
  // incomplete phase without acknowledging it and reports forward progress.
  // Unchanged partial output is rejected; attempts still require reconciliation.
  // Uncertain/unavailable outcomes retain the prior bytes.
  std::string_view* confirmedCheckpoint = nullptr;
};
// NotCommitted proves this fresh attempt had no remote effect. It cannot clear
// an earlier uncertain attempt. The owner retains capture/checkpoint for retry.
// Checkpointed means a durable partial batch, never phase completion.
// Worker-only contract. No protocol DTO, session or transport escapes here.
// Neutral credential captures enter only through the private auth boundary.
// Phase adapters must deduplicate by (adapter, owner, entry.id, phase), or reconcile
// an uncertain attempt before writing. Confirmed means a durable remote commit.
class ServerAdapter : public AuthAdapter {
 public:
  virtual ~ServerAdapter() = default;
  virtual Capabilities capabilities() const = 0;
  virtual const char* serviceLabel() const { return ""; }
  virtual Snapshot cachedSnapshot() const = 0;
  virtual ConnectionHealth connectionHealth(uint32_t) { return ConnectionHealth::Skipped; }
  // Optional supported plugin/broker implementation. Absence keeps account
  // sign-in explicitly Limited; retained connector support is independent.
  virtual AccountSignInAdapter* accountSignInAdapter(Account&) { return nullptr; }
  // Normalized saved account statistics; no network or fetch-time inclusion inference.
  // False leaves the caller's result absent. Publication is separate from F18b delivery.
  virtual bool cachedReadingStats(RemoteReadingStats&) const { return false; }
  // F39 current-reader evidence, exact book/edition and measured pace. Cached
  // only: false until native binding/coverage is proven, never a title join.
  virtual bool cachedReadingForecast(ReadingForecast&) const { return false; }
  // Requested by the serialized Home worker. Acquisition participates only in
  // an already-admitted catalog/sync session; cached getters never perform I/O.
  virtual bool requestAchievementSummary(uint32_t) { return false; }
  virtual bool cachedAchievementSummary(uint32_t, AchievementSummary&, uint64_t&, bool&) const { return false; }
  // Borrowed worker cursor, absent until authenticated catalog transport is available.
  virtual BookStatusSource* bookStatusSource() { return nullptr; }
  virtual CatalogSource* catalogSource() { return nullptr; }
  // Serialized worker session selection; connector tokens are process-local.
  // No credential or protocol value crosses this boundary. A failed selection
  // clears the previous selection, never falling back to a different login.
  virtual bool selectSyncSession(uint32_t) { return false; }
  virtual void endSyncSession() {}
  virtual bool startCatalog(std::string_view) { return false; }
  virtual AuthError sessionError() const { return AuthError::Unavailable; }
  virtual bool recoveredDownload(storage::ScopeView, const CatalogRow&, DownloadStatus&, uint8_t&) const {
    return false;
  }
  virtual bool copyProtected(const char*) const { return false; }
  virtual bool localCopyClaim(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) { return false; }
  virtual bool resolveCopy(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) { return false; }
  virtual DownloadStatus acquire(Account&, const SyncWorkRequest&, const AcquisitionRequest&, AcquisitionObserver) {
    return {0, 1, 0, 0, DownloadState::Failed, DownloadError::Unavailable};
  }
  virtual DownloadSource* downloadSource() { return nullptr; }
  // Main-loop local recovery before reader exposure/admission. No networking.
  virtual bool recoverSyncCopies(DeliveryTicket) { return true; }
  // Sole admitted worker only. Native evidence, catalog and phase composition
  // remain behind this neutral boundary. Publication is adopted after join.
  virtual SyncWorkResult synchronize(Account&, const SyncWorkRequest&, SyncPublication&) {
    return SyncWorkResult::Unavailable;
  }
  virtual PhaseOutcome syncPhase(const SyncWriterToken&, const PhaseRequest&) { return PhaseOutcome::Unavailable; }
  virtual PhaseOutcome finishPhase(const SyncWriterToken&, const FinishRequest&) { return PhaseOutcome::Unavailable; }
  virtual CommandStatus deliver(const SyncWriterToken& token, Intent intent) = 0;
};

// Concrete wiring belongs to the adapter; bootstrap never names a vendor.
ServerAdapter& defaultServerAdapter();
}  // namespace booksync
