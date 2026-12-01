// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateFlow.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
#include <limits>

namespace booksync::update {
UpdateFlow::UpdateFlow(Update& policy, const FlowPorts& ports, version::Identity installed,
                       update_pick::Channel channel)
    : policy_(policy), ports_(ports), installed_(installed), channel_(channel) {
  snprintf(view_.installed, sizeof(view_.installed), "%s", installed.product ? installed.product : "");
  view_.revision = 1;
}
void UpdateFlow::show(UpdateScreen screen) {
  // Never wrap a view identity into a previously admitted command.
  if (view_.revision == std::numeric_limits<uint64_t>::max()) return;
  view_.screen = screen;
  view_.canLeave =
      screen != UpdateScreen::Install && screen != UpdateScreen::Restart && screen != UpdateScreen::RollbackProgress;
  ++view_.revision;
}
void UpdateFlow::cancel() {
  if (transfer_) ports_.cancel(ports_.context);
  transfer_ = false;
}
bool UpdateFlow::submit(UpdateRequest request) {
  if (request.revision != view_.revision || queued_ || view_.revision == std::numeric_limits<uint64_t>::max())
    return false;
  if (writeAttempted_ && request.action != UpdateAction::Restart && request.action != UpdateAction::Back &&
      request.action != UpdateAction::Later)
    return false;
  const auto s = view_.screen;
  bool allowed = false;
  switch (request.action) {
    case UpdateAction::Check:
      allowed = s == UpdateScreen::Unavailable || s == UpdateScreen::Ready || s == UpdateScreen::Deferred ||
                s == UpdateScreen::Success || s == UpdateScreen::Root || s == UpdateScreen::Board ||
                s == UpdateScreen::Signature || s == UpdateScreen::NoRollback || s == UpdateScreen::Interrupted;
      break;
    case UpdateAction::Download:
      allowed = offered_ && (s == UpdateScreen::Ready || s == UpdateScreen::Signature);
      break;
    case UpdateAction::Retry:
      allowed = s == UpdateScreen::Network || s == UpdateScreen::Space;
      break;
    case UpdateAction::Install:
      allowed = staged_ && s == UpdateScreen::Deferred;
      break;
    case UpdateAction::Confirm:
      allowed = staged_ && s == UpdateScreen::Confirm;
      break;
    case UpdateAction::Return:
      allowed = s == UpdateScreen::Unavailable || s == UpdateScreen::Ready || s == UpdateScreen::Deferred ||
                s == UpdateScreen::Interrupted || s == UpdateScreen::Success;
      break;
    case UpdateAction::ConfirmReturn:
      allowed = s == UpdateScreen::Rollback;
      break;
    case UpdateAction::Restart:
      allowed = s == UpdateScreen::Restart || (s == UpdateScreen::RollbackProgress && returnSelected_);
      break;
    case UpdateAction::Back:
    case UpdateAction::Later:
      allowed = view_.canLeave;
      break;
  }
  if (!allowed) return false;
  pending_ = request.action;
  queued_ = true;
  return true;
}
void UpdateFlow::result(Result value, UpdateScreen success, bool returning) {
  switch (value) {
    case Result::Started:
      view_.percent = 100;
      if (returning && success == UpdateScreen::Restart) {
        returnSelected_ = true;
        show(UpdateScreen::RollbackProgress);
      } else
        show(success);
      break;
    case Result::Deferred:
    case Result::Activation:
    case Result::Busy:
      show(returning ? UpdateScreen::Rollback : UpdateScreen::Deferred);
      break;
    case Result::Board:
      show(UpdateScreen::Board);
      break;
    case Result::Layout:
      show(UpdateScreen::Layout);
      break;
    case Result::Root:
      show(UpdateScreen::Root);
      break;
    case Result::Trust:
    case Result::Version:
      show(UpdateScreen::Signature);
      break;
    case Result::Unavailable:
      show(returning ? UpdateScreen::NoRollback : UpdateScreen::Unavailable);
      break;
    case Result::Incomplete:
      show(UpdateScreen::Signature);
      break;
    // A failed write may already have selected the target. Only recover() can
    // claim that the previous working image actually booted.
    case Result::ReceiptStorage:
    case Result::Failed:
      show(UpdateScreen::Unavailable);
      break;
  }
}
void UpdateFlow::tick(uint64_t presentedRevision) {
  if (queued_ && pending_ == UpdateAction::Restart && presentedRevision != view_.revision) return;
  if (queued_) {
    queued_ = false;
    switch (pending_) {
      case UpdateAction::Check:
        cancel();
        release_ = {};
        offered_ = false;
        staged_ = false;
        view_.available[0] = '\0';
        show(UpdateScreen::Check);
        downloading_ = false;
        transfer_ = ports_.check(ports_.context);
        if (!transfer_) show(UpdateScreen::Network);
        return;
      case UpdateAction::Download:
      case UpdateAction::Retry:
        cancel();
        staged_ = false;
        view_.percent = 0;
        show(UpdateScreen::Download);
        downloading_ = true;
        // A failed initial feed check has no candidate to retry downloading.
        if (!offered_) {
          downloading_ = false;
          transfer_ = ports_.check(ports_.context);
          show(UpdateScreen::Check);
        } else
          transfer_ = ports_.download(ports_.context, release_);
        if (!transfer_) show(UpdateScreen::Network);
        return;
      case UpdateAction::Back:
      case UpdateAction::Later:
        cancel();
        if (writeAttempted_) {
          show(UpdateScreen::Unavailable);
          return;
        }
        show(staged_ ? UpdateScreen::Deferred : offered_ ? UpdateScreen::Ready : UpdateScreen::Unavailable);
        return;
      case UpdateAction::Install:
        result(policy_.inspect(release_, installed_, channel_), UpdateScreen::Confirm);
        return;
      case UpdateAction::Confirm:
        // The synchronous writer has not started; download progress is unrelated.
        view_.percent = 0;
        // Publish the uncancellable state before executing any flash work.
        show(UpdateScreen::Install);
        return;
      case UpdateAction::Return:
        show(policy_.canReturn() ? UpdateScreen::Rollback : UpdateScreen::NoRollback);
        return;
      case UpdateAction::ConfirmReturn:
        view_.percent = 0;
        show(UpdateScreen::RollbackProgress);
        return;
      case UpdateAction::Restart: {
        const auto permission = policy_.restart();
        // Installation has already selected a target. Keep the restart value
        // pending while hidden/reading/busy; never describe it as uninstalled.
        if (permission != Result::Deferred && permission != Result::Activation && permission != Result::Busy)
          result(permission, returnSelected_ ? UpdateScreen::RollbackProgress : UpdateScreen::Restart, returnSelected_);
        return;
      }
    }
  }
  if (view_.screen == UpdateScreen::Install) {
    if (presentedRevision != view_.revision) return;
    const auto installed = policy_.install(release_, installed_, channel_);
    writeAttempted_ = policy_.receipt().phase == Phase::Writing || policy_.receipt().phase == Phase::AwaitBoot;
    result(installed, UpdateScreen::Restart);
    return;
  }
  if (view_.screen == UpdateScreen::RollbackProgress) {
    if (returnSelected_) return;
    if (presentedRevision != view_.revision) return;
    const auto returned = policy_.returnPrevious();
    writeAttempted_ = policy_.receipt().phase == Phase::Writing || policy_.receipt().phase == Phase::AwaitBoot;
    result(returned, UpdateScreen::Restart, true);
    return;
  }
  if (!transfer_) {
    if (staged_ && view_.screen == UpdateScreen::Check && presentedRevision == view_.revision)
      result(policy_.inspect(release_, installed_, channel_), UpdateScreen::Confirm);
    return;
  }
  // Fast local/error responses must not skip the actual waiting/progress frame.
  if (presentedRevision != view_.revision) return;
  size_t done = 0, total = 0;
  // The port owns candidate storage while downloading and must not modify the
  // pinned selection. No second ~1 KiB Release local on the main-loop stack.
  const auto status = ports_.poll(ports_.context, downloading_ ? nullptr : &release_, done, total);
  if (status == Transfer::Pending) {
    if (downloading_ && total && done <= total) {
      // Divide before narrowing; avoid size_t overflow for malicious totals.
      uint8_t percent = 0;
      for (unsigned n = 1; n <= 100; ++n) {
        const auto threshold = (total / 100) * n + ((total % 100) * n + 99) / 100;
        if (done < threshold) break;
        percent = static_cast<uint8_t>(n);
      }
      if (percent >= view_.percent && percent != view_.percent) {
        view_.percent = percent;
        show(UpdateScreen::Download);
      }
    }
    return;
  }
  cancel();
  switch (status) {
    case Transfer::VerifiedFeed:
      if (!downloading_ && !release_.tagFound) {
        offered_ = false;
        show(UpdateScreen::Unavailable);  // Verified empty/withdrawn feed, no offer.
        return;
      }
      if (!std::memchr(release_.tagName, 0, sizeof(release_.tagName)) ||
          !std::memchr(release_.booksyncVersion, 0, sizeof(release_.booksyncVersion)) ||
          !std::memchr(release_.firmwareUrl, 0, sizeof(release_.firmwareUrl)) ||
          !std::memchr(release_.firmwareSha256, 0, sizeof(release_.firmwareSha256)) || downloading_ ||
          !update_pick::eligible(release_, channel_) || !update_pick::newer(release_, installed_)) {
        show(UpdateScreen::Signature);
        return;
      }
      if (!update_pick::newer(release_, installed_)) {
        show(UpdateScreen::Unavailable);
        return;
      }
      offered_ = true;
      snprintf(view_.available, sizeof(view_.available), "%s", release_.booksyncVersion);
      show(UpdateScreen::Ready);
      return;
    case Transfer::Downloaded:
      if (!downloading_ || !total || done != total || total != release_.firmwareSize) {
        show(UpdateScreen::Network);
        return;
      }
      staged_ = true;
      show(UpdateScreen::Check);
      return;
    case Transfer::Space:
      show(UpdateScreen::Space);
      return;
    case Transfer::Layout:
      show(UpdateScreen::Layout);
      return;
    case Transfer::Root:
      show(UpdateScreen::Root);
      return;
    case Transfer::Signature:
      show(UpdateScreen::Signature);
      return;
    case Transfer::Network:
      show(UpdateScreen::Network);
      return;
    case Transfer::Cancelled:
      show(offered_ ? UpdateScreen::Ready : UpdateScreen::Unavailable);
      return;
    case Transfer::Pending:
      return;
  }
}
bool UpdateFlow::restore(const Feed::Release& cached) {
  if (transfer_ || queued_ || writeAttempted_ || view_.screen != UpdateScreen::Unavailable ||
      !memchr(cached.tagName, 0, sizeof(cached.tagName)) ||
      !memchr(cached.booksyncVersion, 0, sizeof(cached.booksyncVersion)) ||
      !memchr(cached.firmwareUrl, 0, sizeof(cached.firmwareUrl)) ||
      !memchr(cached.firmwareSha256, 0, sizeof(cached.firmwareSha256)) || !update_pick::newer(cached, installed_))
    return false;
  const auto checked = policy_.inspect(cached, installed_, channel_);
  if (checked == Result::Deferred || checked == Result::Busy || checked == Result::Activation ||
      checked == Result::Unavailable)
    return false;
  release_ = cached;
  staged_ = checked == Result::Started;
  offered_ = true;
  snprintf(view_.available, sizeof(view_.available), "%s", cached.booksyncVersion);
  result(checked, UpdateScreen::Confirm);
  return true;
}
bool UpdateFlow::resumeOffer(const Feed::Release& cached, bool noSpace) {
  if (transfer_ || queued_ || writeAttempted_ || view_.screen != UpdateScreen::Unavailable ||
      !memchr(cached.tagName, 0, sizeof(cached.tagName)) ||
      !memchr(cached.booksyncVersion, 0, sizeof(cached.booksyncVersion)) ||
      !memchr(cached.firmwareUrl, 0, sizeof(cached.firmwareUrl)) ||
      !memchr(cached.firmwareSha256, 0, sizeof(cached.firmwareSha256)) || !update_pick::eligible(cached, channel_) ||
      !update_pick::newer(cached, installed_))
    return false;
  release_ = cached;
  offered_ = true;
  snprintf(view_.available, sizeof(view_.available), "%s", cached.booksyncVersion);
  show(noSpace ? UpdateScreen::Space : UpdateScreen::Ready);
  return true;
}
bool UpdateFlow::recover() {
  if (transfer_ || queued_ || !policy_.recover()) return false;
  switch (policy_.receipt().phase) {
    case Phase::Complete:
    case Phase::Returned:
      show(UpdateScreen::Success);
      return true;
    case Phase::Interrupted:
      show(UpdateScreen::Interrupted);
      return true;
    default:
      return false;
  }
}
}  // namespace booksync::update

// Deliberately dormant until the production evidence/source port is reviewed.
// Keep all service methods in physical size evidence; never called at runtime.
extern "C" __attribute__((used, retain)) bool booksync_update_flow_link(booksync::update::UpdateFlow& flow) {
  flow.submit({booksync::UpdateAction::Check, flow.updateValue().revision});
  flow.tick();
  return flow.recover();
}
