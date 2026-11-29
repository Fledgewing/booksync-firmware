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
  bool run(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, storage::ScopeView,
           bool resumeOnly) override;

 private:
  CopyJobs jobs_;
  DeliveryTicket owner_{};
  bool ready_ = false, replaced_ = false;
};
}  // namespace booksync::server
