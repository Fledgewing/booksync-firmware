// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/BookDetail.h"
namespace booksync {
bool BookDetailSurface::current() const {
  const auto owner = library_.accountView().ticket;
  return owner.owner == request_.owner.owner && owner.epoch == request_.owner.epoch;
}
bool BookDetailSurface::enterDetail(BookKey key) {
  leaveDetail();
  if (nextRequest_ == UINT64_MAX) return false;
  request_ = {};
  request_.book = key;
  request_.owner = library_.accountView().ticket;
  request_.request = ++nextRequest_;
  value_ = {};
  depth_ = 0;
  live_ = true;
  if (!send(DetailAction::Begin)) {
    leaveDetail();
    return false;
  }
  pollDetail();
  return true;
}
void BookDetailSurface::leaveDetail() {
  if (live_) {
    library_.retireOpen(request_.book);
    library_.retireBookDetail(request_.request);
  }
  live_ = pending_ = false;
  depth_ = count_ = focus_ = 0;
}
bool BookDetailSurface::send(DetailAction action, uint64_t choice) {
  if (!live_ || !current()) return false;
  if (request_.operation == UINT64_MAX) return false;
  ++request_.operation;
  request_.action = action;
  request_.choice = choice;
  request_.revision = value_.revision;
  request_.token = value_.token;
  request_.page = action == DetailAction::Metadata && value_.page ? value_.page - 1 : value_.page;
  pending_ = library_.detailAction(request_) == CommandStatus::Accepted;
  return pending_;
}
bool BookDetailSurface::pollDetail() {
  if (!live_) return false;
  if (!current()) {
    leaveDetail();
    return true;
  }
  static_cast<DetailCore&>(candidate_) = library_.detailCore();
  if (candidate_.request != request_.request || candidate_.operation != request_.operation ||
      candidate_.revision <= value_.revision)
    return false;
  if (candidate_.availability == Availability::Unavailable || candidate_.availability == Availability::Unsupported) {
    leaveDetail();
    return true;
  }
  candidate_.book = library_.detailBookRow();
  auto copyDetailField = [this](DetailTextField field, auto& detailDestination) {
    for (uint8_t part = 0; part * 128u < detailDestination.size(); ++part) {
      const auto slice = library_.detailText(field, part);
      for (unsigned i = 0; i < 128 && part * 128u + i < detailDestination.size(); ++i)
        detailDestination[part * 128u + i] = slice.text[i];
    }
  };
  copyDetailField(DetailTextField::Author, candidate_.author);
  copyDetailField(DetailTextField::Series, candidate_.series);
  copyDetailField(DetailTextField::SeriesKey, candidate_.seriesKey);
  copyDetailField(DetailTextField::Description, candidate_.description);
  for (uint8_t i = 0; i < candidate_.files.size(); ++i) candidate_.files[i] = library_.detailFile(i);
  const auto stamp = library_.detailCore();
  if (stamp.revision != candidate_.revision || stamp.operation != candidate_.operation ||
      stamp.request != candidate_.request)
    return false;
  if (candidate_.request != request_.request || candidate_.operation != request_.operation ||
      !(candidate_.book.key == request_.book) || candidate_.owner.owner != request_.owner.owner ||
      candidate_.owner.epoch != request_.owner.epoch || candidate_.revision <= value_.revision ||
      candidate_.availability != Availability::Ready || unsigned(candidate_.scene) > unsigned(DetailScene::Removed) ||
      candidate_.fileCount > candidate_.files.size() || !candidate_.pages || candidate_.page >= candidate_.pages)
    return false;
  // Cancel wins presentation ownership even when completion wins the file race.
  if (scene_ == DetailScene::Canceling && candidate_.scene != DetailScene::Canceled &&
      candidate_.scene != DetailScene::Ready && candidate_.scene != DetailScene::DownloadError)
    return false;
  const auto old = scene_;
  const bool keepLocalPanel =
      !pending_ && (scene_ == DetailScene::Menu || scene_ == DetailScene::Limited || scene_ == DetailScene::Consent) &&
      candidate_.scene == value_.scene;
  value_ = candidate_;
  value_.book.title.back() = value_.author.back() = value_.series.back() = value_.seriesKey.back() = 0;
  value_.description.back() = 0;
  for (auto& detailOption : value_.files) detailOption.label.back() = 0;
  pending_ = false;
  if (old == DetailScene::Canceling && value_.scene == DetailScene::Ready) value_.scene = DetailScene::Canceled;
  if (keepLocalPanel) {
    controls();
    return true;
  }
  const bool root = value_.scene == DetailScene::Local || value_.scene == DetailScene::Remote ||
                    value_.scene == DetailScene::Offline || value_.scene == DetailScene::OfflineRemote ||
                    value_.scene == DetailScene::Ready || value_.scene == DetailScene::Removed;
  if (root) depth_ = 0;
  if (value_.scene != old || !count_)
    presentDetail(value_.scene,
                  !root && count_ != 0 && (depth_ == 0 || old == DetailScene::Menu || old == DetailScene::Limited));
  else
    controls();
  return true;
}
void BookDetailSurface::presentDetail(DetailScene scene, bool keepDetailCaller) {
  if (keepDetailCaller && scene != scene_ && depth_ < history_.size()) history_[depth_++] = {scene_, focus_};
  scene_ = scene;
  focus_ = 0;
  controls();
  if (scene == DetailScene::Consent || scene == DetailScene::SpaceError || scene == DetailScene::VerifyError ||
      scene == DetailScene::OpenError)
    focus_ = count_ - 1;
}
void BookDetailSurface::controls() {
  count_ = 0;
  auto appendDetailControl = [this](DetailControl c, uint8_t choice = 0) {
    if (count_ < buttons_.size()) buttons_[count_++] = {c, choice};
  };
  using C = DetailControl;
  using S = DetailScene;
  switch (scene_) {
    case S::Local:
    case S::Remote:
    case S::Offline:
    case S::OfflineRemote:
    case S::Ready:
    case S::Removed:
      appendDetailControl(value_.canOpen ? C::LocalOpen : C::Download);
      appendDetailControl(C::More);
      if (value_.seriesKey[0] && scene_ != S::Offline && scene_ != S::OfflineRemote && scene_ != S::Ready &&
          scene_ != S::Removed)
        appendDetailControl(C::Series);
      break;
    case S::Metadata:
      appendDetailControl(C::Previous);
      if (value_.seriesKey[0]) appendDetailControl(C::Series);
      appendDetailControl(C::Back);
      break;
    case S::Menu:
    case S::Limited:
      if (value_.canOpen)
        appendDetailControl(C::LocalOpen);
      else if (value_.canDownload)
        appendDetailControl(C::Download);
      if (value_.seriesKey[0]) appendDetailControl(C::Series);
      if (value_.canStatus && value_.status != QueryShow::Unknown)
        appendDetailControl(value_.status == QueryShow::Finished ? C::MarkUnread : C::MarkRead);
      if (value_.canRemove) appendDetailControl(C::Remove);
      appendDetailControl(C::Back);
      break;
    case S::Consent:
      appendDetailControl(C::Connect);
      appendDetailControl(C::Cancel);
      break;
    case S::Files:
      for (uint8_t i = 0; i < value_.fileCount; ++i) appendDetailControl(C::ChooseFile, i);
      appendDetailControl(C::Cancel);
      break;
    case S::Download:
    case S::DownloadUnknown:
      appendDetailControl(C::CancelDownload);
      appendDetailControl(C::Back);
      break;
    case S::Canceled:
    case S::Missing:
      appendDetailControl(C::Download);
      appendDetailControl(C::Back);
      break;
    case S::ConnectError:
    case S::DownloadError:
    case S::SpaceError:
    case S::VerifyError:
    case S::LinkError:
    case S::OpenError:
    case S::StatusError:
      appendDetailControl(C::Retry);
      appendDetailControl(C::Back);
      break;
    case S::Status:
      appendDetailControl(C::Undo);
      appendDetailControl(C::Done);
      break;
    case S::Remove:
      appendDetailControl(C::Keep);
      appendDetailControl(C::Remove);
      break;
    default:
      appendDetailControl(C::Back);
      break;
  }
  if (focus_ >= count_) focus_ = 0;
}
void BookDetailSurface::stepDetail(int direction) {
  if (live_ && count_) focus_ = (focus_ + count_ + direction) % count_;
}
void BookDetailSurface::selectDetail(uint8_t i) {
  if (i < count_) focus_ = i;
}
void BookDetailSurface::backDetail() {
  if (!live_) return;
  // Retire delivery when departing a transfer; a durable transfer may continue.
  if (scene_ == DetailScene::Download || scene_ == DetailScene::DownloadUnknown || scene_ == DetailScene::Canceling) {
    const auto key = request_.book;
    const auto focus = depth_ ? history_[0].focus : uint8_t(0);
    enterDetail(key);
    focus_ = focus < count_ ? focus : 0;
    return;
  }
  if (scene_ == DetailScene::UndoStale) {
    send(DetailAction::ReleaseUndo);
    depth_ = depth_ ? 1 : 0;
  }
  if (scene_ == DetailScene::RemoveError) {
    // An obsolete file token must never be reused after the error.
    if (send(DetailAction::PreviewRemoval)) return;
    depth_ = depth_ ? 1 : 0;
  }
  if (scene_ == DetailScene::Status)
    send(DetailAction::ReleaseUndo);
  else if (scene_ != DetailScene::UndoStale)
    send(DetailAction::Close);
  if (request_.operation == UINT64_MAX) {
    leaveDetail();
    return;
  }
  ++request_.operation;
  pending_ = false;
  if (!depth_) {
    leaveDetail();
    return;
  }
  const auto parent = history_[--depth_];
  scene_ = parent.scene;
  focus_ = parent.focus;
  controls();
}
void BookDetailSurface::activateDetail() {
  if (!live_ || !count_ || !current()) return;
  using C = DetailControl;
  const auto control = buttons_[focus_];
  if (pending_ && control.action != C::Back && control.action != C::Cancel && control.action != C::Keep &&
      control.action != C::Done)
    return;
  switch (control.action) {
    case C::Back:
    case C::Cancel:
    case C::Keep:
    case C::Done:
      backDetail();
      break;
    case C::More:
      library_.retireOpen(request_.book);
      presentDetail(value_.canStatus || value_.canDownload || value_.canRemove ? DetailScene::Menu
                                                                               : DetailScene::Limited);
      break;
    case C::LocalOpen:
      if (value_.canOpen && library_.open(request_.book) != CommandStatus::Accepted)
        presentDetail(DetailScene::OpenError);
      break;
    case C::Series:
      library_.retireOpen(request_.book);
      library_.showCatalogSeries(value_.seriesKey);
      break;
    case C::Previous:
      send(DetailAction::Metadata);
      break;
    case C::Download:
      if (!value_.canDownload) break;
      if (!value_.online)
        presentDetail(DetailScene::Consent);
      else
        send(DetailAction::Download);
      break;
    case C::Connect:
      if (!send(DetailAction::Connect)) presentDetail(DetailScene::ConnectError);
      break;
    case C::ChooseFile:
      send(DetailAction::ChooseFile, value_.files[control.choice].choice);
      break;
    case C::CancelDownload:
      if (send(DetailAction::CancelDownload)) presentDetail(DetailScene::Canceling);
      break;
    case C::Retry:
      if (scene_ == DetailScene::OpenError) {
        if (value_.canOpen) library_.open(request_.book);
      } else
        send(scene_ == DetailScene::ConnectError ? DetailAction::Connect : DetailAction::Retry);
      break;
    case C::MarkRead:
      send(DetailAction::MarkRead);
      break;
    case C::MarkUnread:
      send(DetailAction::MarkUnread);
      break;
    case C::Undo:
      send(DetailAction::Undo);
      break;
    case C::Remove:
      send(scene_ == DetailScene::Remove ? DetailAction::Remove : DetailAction::PreviewRemoval);
      break;
  }
}
}  // namespace booksync
