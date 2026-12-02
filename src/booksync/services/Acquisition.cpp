// SPDX-License-Identifier: GPL-3.0-or-later
#include "Acquisition.h"
namespace booksync {
bool Acquisition::same(DeliveryTicket owner) const {
  return owner.owner && owner.owner == request_.owner.owner && owner.epoch == request_.owner.epoch;
}
CommandStatus Acquisition::request(const AcquisitionRequest& value) {
  if (busy() || value.action > AcquisitionAction::Resume) return CommandStatus::Unavailable;
  if (!value.owner.owner || !value.owner.epoch || !value.server[0] || value.server.back() || !value.account[0] ||
      value.account.back())
    return CommandStatus::Unavailable;
  if (value.action == AcquisitionAction::Resume &&
      (!same(value.owner) || !(value.book == request_.book) || !value.job || value.job != cached_.id ||
       cached_.state == DownloadState::Complete))
    return CommandStatus::Unavailable;
  if (value.action == AcquisitionAction::Start && next_ == UINT64_MAX) return CommandStatus::Unavailable;
  request_ = value;
  cancel_.store(false);
  mailbox_ = {};
  if (value.action == AcquisitionAction::Resume) {
    request_.job = nativeId_;
    cached_.error = DownloadError::None;
  } else {
    publicId_ = value.action == AcquisitionAction::Start ? ++next_ : 0;
    nativeId_ = 0;
    cached_ = {publicId_, 1, 0, 0, DownloadState::Paused};
  }
  pending_ = true;
  return CommandStatus::Accepted;
}
CommandStatus Acquisition::cancel(uint64_t id, DeliveryTicket owner) {
  adopt();
  if (!same(owner) || !id || id != cached_.id || cached_.state == DownloadState::Complete)
    return CommandStatus::Unavailable;
  cancel_.store(true);
  return CommandStatus::Accepted;
}
bool Acquisition::take(AcquisitionRequest& out) {
  if (!pending_ || running_) return false;
  out = request_;
  pending_ = false;
  running_ = true;
  return true;
}
void Acquisition::adopt() {
  // Never spin on the single-core device: if preempted inside the tiny worker
  // copy, the main loop simply retains its last complete publication this tick.
  if (lock_.test_and_set(std::memory_order_acquire)) return;
  if (mailbox_.sequence) {
    const auto next = cached_.sequence + 1;
    cached_ = mailbox_;
    cached_.id = publicId_;
    cached_.sequence = next;
    mailbox_ = {};
  }
  lock_.clear(std::memory_order_release);
}
void Acquisition::settled(DownloadStatus value) {
  // Called after worker join, so no mailbox borrower remains.
  nativeId_ = value.id;
  value.id = publicId_;
  value.sequence = cached_.sequence + 1;
  cached_ = value;
  mailbox_ = {};
  running_ = false;
}
bool Acquisition::restore(const AcquisitionRequest& value, DownloadStatus native) {
  if (busy() || !native.id || !value.owner.owner || !value.owner.epoch || next_ == UINT64_MAX) return false;
  if (same(value.owner) && request_.book == value.book && nativeId_ == native.id) return true;
  request_ = value;
  nativeId_ = native.id;
  publicId_ = ++next_;
  native.id = publicId_;
  native.sequence = 1;
  cached_ = native;
  mailbox_ = {};
  cancel_.store(false);
  return true;
}
DownloadStatus Acquisition::status(BookKey book, DeliveryTicket owner) {
  if (!same(owner) || !(book == request_.book)) return {};
  adopt();
  return cached_;
}
DownloadStatus Acquisition::status(uint64_t id, DeliveryTicket owner) {
  if (!same(owner)) return {};
  adopt();
  return id && id == cached_.id ? cached_ : DownloadStatus{};
}
AcquisitionObserver Acquisition::observer() {
  return {this,
          [](void* raw, DownloadStatus value) {
            auto& self = *static_cast<Acquisition*>(raw);
            if (self.lock_.test_and_set(std::memory_order_acquire)) return;
            self.mailbox_ = value;
            self.lock_.clear(std::memory_order_release);
          },
          [](void* raw) { return static_cast<Acquisition*>(raw)->cancel_.load(); }};
}
}  // namespace booksync
