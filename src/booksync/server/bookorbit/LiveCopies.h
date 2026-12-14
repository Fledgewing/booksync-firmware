// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LiveAdapter.h"
#include "booksync/services/CopyJobs.h"
namespace booksync::server {
// One retained F24 descriptor. Main loop recovers locally before admission;
// the existing Library worker alone executes and links replacement bytes.
class LiveCopies final : public LiveCopyCoordinator {
 public:
  LiveCopies();
  bool recover(DeliveryTicket) override;
  bool bindingsChanged() const override { return bindingsChanged_; }
  void bindingsAdopted() override { bindingsChanged_ = false; }
  bool recovered(storage::ScopeView, const CatalogRow&, DownloadStatus&, uint8_t&) const override;
  bool reservesFile(const char*) const override;
  bool claim(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) override;
  bool resolve(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) override;
  DownloadStatus acquire(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, const AcquisitionRequest&,
                         AcquisitionObserver) override;
  bool run(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, storage::ScopeView,
           bool resumeOnly) override;
  bool runBorrowed(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, storage::ScopeView,
                   bool resumeOnly, CopyBorrow&) override;

 private:
  bool runImpl(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, storage::ScopeView, bool resumeOnly,
               CopyBorrow*);
  CopyJobs jobs_;
  DeliveryTicket owner_{};
  bool acquisition_ = false, bindingsChanged_ = false;
  bool ready_ = false, replaced_ = false;
};
}  // namespace booksync::server
