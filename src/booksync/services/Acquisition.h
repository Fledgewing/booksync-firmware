// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <atomic>

#include "booksync/interface/CatalogView.h"
#include "booksync/interface/Commands.h"
#include "booksync/interface/Delivery.h"
#include "booksync/interface/Downloads.h"
namespace booksync {
enum class AcquisitionAction : uint8_t { Connect, Start, Resume };
// Frozen main-loop selection; interpreted only by the admitted worker. Routing
// scope is not a credential and may never authorize another selected account.
struct AcquisitionRequest {
  DeliveryTicket owner{};
  BookKey book{};
  std::array<char, 129> server{}, account{};
  uint64_t job = 0;
  uint8_t ordinal = 0;
  AcquisitionAction action = AcquisitionAction::Connect;
};
struct AcquisitionObserver {
  void* context = nullptr;
  void (*publish)(void*, DownloadStatus) = nullptr;
  bool (*cancel)(void*) = nullptr;
};
// One main-loop inbox and one bounded worker mailbox. No second runner/task or
// journal. The worker never touches UI publication; main adopts after a try-lock.
class Acquisition final {
 public:
  CommandStatus request(const AcquisitionRequest&);
  CommandStatus cancel(uint64_t, DeliveryTicket);
  bool take(AcquisitionRequest&);
  void settled(DownloadStatus);
  bool restore(const AcquisitionRequest&, DownloadStatus);
  DownloadStatus status(BookKey, DeliveryTicket);
  DownloadStatus status(uint64_t, DeliveryTicket);
  AcquisitionObserver observer();
  bool busy() const { return pending_ || running_; }

 private:
  AcquisitionRequest request_{};
  DownloadStatus cached_{}, mailbox_{};
  std::atomic_flag lock_ = ATOMIC_FLAG_INIT;
  std::atomic<bool> cancel_{false};
  uint64_t next_ = 0, publicId_ = 0, nativeId_ = 0;
  bool pending_ = false, running_ = false;
  void adopt();
  bool same(DeliveryTicket) const;
};
}  // namespace booksync
