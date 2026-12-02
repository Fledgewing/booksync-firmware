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
  live_ = pending_ = opening_ = lookupSuspended_ = false;
  transfer_ = DownloadStage::None;
  job_ = {};
  canceling_ = cancelSent_ = false;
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
  if (action != DetailAction::Metadata) request_.page = value_.page;
  if (action == DetailAction::Download || action == DetailAction::Connect || action == DetailAction::ChooseFile ||
      action == DetailAction::CancelDownload ||
      (action == DetailAction::Retry && scene_ != DetailScene::StatusError && scene_ != DetailScene::OpenError))
    return transferAction(action, choice);
  pending_ = library_.detailAction(request_) == CommandStatus::Accepted;
  return pending_;
}
void BookDetailSurface::presentTransfer(DetailScene scene) {
  pending_ = false;
  if (scene_ != scene)
    presentDetail(scene, depth_ == 0);
  else
    controls();
}
bool BookDetailSurface::transferAction(DetailAction action, uint64_t choice) {
  // The same public commands/job identity used by CatalogSurface. This owner
  // changes only presentation and never starts another transport or writer.
  if (action == DetailAction::Connect) {
    if (library_.connectForDownload(request_.book) != CommandStatus::Accepted) return false;
    transfer_ = DownloadStage::Connecting;
    pending_ = true;
    return true;
  }
  if (action == DetailAction::CancelDownload) {
    transfer_ = DownloadStage::Active;
    if (!job_.id) job_ = library_.bookDownloadStatus(request_.book);
    canceling_ = true;
    cancelSent_ = job_.id && library_.cancelDownload(job_.id) == CommandStatus::Accepted;
    canceling_ = cancelSent_ || !job_.id;
    return canceling_;
  }
  if (action == DetailAction::Retry && job_.id) {
    if (library_.resumeDownload(job_.id) != CommandStatus::Accepted) return false;
    canceling_ = cancelSent_ = false;
    transfer_ = DownloadStage::Active;
    presentTransfer(job_.totalKnown ? DetailScene::Download : DetailScene::DownloadUnknown);
    return true;
  }
  if (action == DetailAction::ChooseFile) {
    // The public facade's opaque manifest ordinal is one byte. Never truncate
    // an invalid wider token or derive a path/server identity from it.
    const auto previous = library_.bookDownloadStatus(request_.book);
    if (choice > UINT8_MAX || library_.download(request_.book, uint8_t(choice)) != CommandStatus::Accepted) {
      presentTransfer(DetailScene::DownloadError);
      return false;
    }
    excludedJob_ = previous.state == DownloadState::Complete ? previous.id : 0;
    job_ = {};
    canceling_ = cancelSent_ = false;
    transfer_ = DownloadStage::Active;
    presentTransfer(DetailScene::DownloadUnknown);
    return true;
  }
  const auto existing = library_.bookDownloadStatus(request_.book);
  if (action == DetailAction::Download && existing.id && existing.state == DownloadState::Canceled) {
    job_ = existing;
    return transferAction(DetailAction::Retry, 0);
  }
  if (existing.id && existing.state != DownloadState::Missing && existing.state != DownloadState::Complete) {
    job_ = {};
    excludedJob_ = 0;
    transfer_ = DownloadStage::Active;
    pollTransfer();
    return true;
  }
  transfer_ = DownloadStage::Choices;
  pending_ = true;
  pollTransfer();
  return true;
}
bool BookDetailSurface::pollTransfer() {
  if (transfer_ == DownloadStage::Connecting) {
    const auto detailSummary = library_.catalogSummary();
    if (!detailSummary.online) {
      const auto connection = library_.bookDownloadStatus(request_.book);
      if (connection.state == DownloadState::Failed || connection.state == DownloadState::Paused) {
        transfer_ = DownloadStage::None;
        presentTransfer((connection.error == DownloadError::Authentication || !detailSummary.downloadLogin)
                            ? DetailScene::AuthError
                            : DetailScene::ConnectError);
        return true;
      }
      return false;
    }
    value_.online = true;
    transfer_ = DownloadStage::Choices;
  }
  if (transfer_ == DownloadStage::Choices) {
    library_.readDownloadChoices(request_.book, choices_);
    if (choices_.availability == Availability::NotSaved) return false;
    if (!(choices_.key == request_.book) || choices_.availability != Availability::Ready || !choices_.count ||
        choices_.count > DownloadChoiceRows) {
      transfer_ = DownloadStage::None;
      presentTransfer(library_.catalogSummary().downloadLogin ? DetailScene::DownloadError : DetailScene::AuthError);
      return true;
    }
    for (uint8_t i = 0; i < choices_.count; ++i) {
      if (choices_.rows[i].label.back()) {
        transfer_ = DownloadStage::None;
        presentTransfer(DetailScene::DownloadError);
        return true;
      }
      auto& detailOption = value_.files[i];
      detailOption.label.fill(0);
      for (unsigned n = 0; n < choices_.rows[i].label.size(); ++n) detailOption.label[n] = choices_.rows[i].label[n];
      detailOption.choice = choices_.rows[i].ordinal;
    }
    value_.fileCount = choices_.count;
    presentTransfer(DetailScene::Files);
    if (choices_.count == 1) transferAction(DetailAction::ChooseFile, value_.files[0].choice);
    return true;
  }
  if (transfer_ != DownloadStage::Active) return false;
  const auto status = library_.bookDownloadStatus(request_.book);
  if (!status.id || status.id == excludedJob_ || (job_.id && status.id != job_.id) ||
      (job_.id && status.sequence <= job_.sequence))
    return false;
  if (canceling_ && !cancelSent_) cancelSent_ = library_.cancelDownload(status.id) == CommandStatus::Accepted;
  const bool changed = !job_.id || status.state != job_.state || status.error != job_.error ||
                       status.totalKnown != job_.totalKnown || status.total != job_.total ||
                       status.received != job_.received;
  const auto prior = job_.state;
  job_ = status;
  value_.received = status.received;
  value_.total = status.totalKnown ? status.total : 0;
  if (!changed) return false;
  if (status.state == DownloadState::Complete) {
    value_.canOpen = true;
    presentTransfer(canceling_ ? DetailScene::Canceled : DetailScene::Ready);
  } else if (status.state == DownloadState::Linking && status.error != DownloadError::None) {
    presentTransfer(DetailScene::LinkError);
  } else if (status.state == DownloadState::Canceled) {
    presentTransfer(DetailScene::Canceled);
  } else if (status.state == DownloadState::Failed || status.state == DownloadState::Paused) {
    const auto error = status.error;
    presentTransfer(error == DownloadError::Authentication                              ? DetailScene::AuthError
                    : error == DownloadError::Connection                                ? DetailScene::ConnectError
                    : error == DownloadError::NoSpace                                   ? DetailScene::SpaceError
                    : error == DownloadError::Digest || error == DownloadError::Edition ? DetailScene::VerifyError
                    : prior == DownloadState::Linking                                   ? DetailScene::LinkError
                    : !library_.catalogSummary().downloadLogin                          ? DetailScene::AuthError
                                                                                        : DetailScene::DownloadError);
  } else if (!canceling_) {
    presentTransfer(status.totalKnown && status.total ? DetailScene::Download : DetailScene::DownloadUnknown);
  }
  return true;
}
void BookDetailSurface::suspendDetailLookup() {
  if (live_ && opening_ && !lookupSuspended_) {
    // The cached controller is enough for a failed-reader return. Release the
    // multi-KiB publisher/catalog scratch before native EPUB parsing on C3.
    library_.retireBookDetail(request_.request);
    lookupSuspended_ = true;
  }
}
bool BookDetailSurface::pollOpen() {
  if (!live_ || !opening_ || !current()) return false;
  const auto detailReport = library_.nativeOpenResult();
  if (detailReport.sequence != openSequence_ || !(detailReport.book == request_.book) ||
      detailReport.owner.owner != request_.owner.owner || detailReport.owner.epoch != request_.owner.epoch)
    return false;
  if (detailReport.state == NativeOpenState::Missing || detailReport.state == NativeOpenState::Failed) {
    opening_ = false;
    if (detailReport.state == NativeOpenState::Missing) value_.canOpen = false;
    presentDetail(detailReport.state == NativeOpenState::Missing ? DetailScene::Missing : DetailScene::OpenError);
    if (lookupSuspended_ && nextRequest_ != UINT64_MAX) {
      lookupSuspended_ = false;
      request_.request = ++nextRequest_;
      request_.operation = 0;
      value_.revision = 0;
      send(DetailAction::Begin);  // New lifetime; old lookup/cover results stay retired.
    }
    return true;
  }
  return false;
}
void BookDetailSurface::openLocal() {
  if (!value_.canOpen) return;
  if (library_.open(request_.book) != CommandStatus::Accepted) {
    presentDetail(DetailScene::OpenError);
    return;
  }
  opening_ = true;
  openSequence_ = library_.nativeOpenResult().sequence;
}
bool BookDetailSurface::pageDetail(int direction) {
  if (!live_ || !current() || pending_) return false;
  if (scene_ != DetailScene::Local && scene_ != DetailScene::Remote && scene_ != DetailScene::Offline &&
      scene_ != DetailScene::OfflineRemote && scene_ != DetailScene::Metadata)
    return false;
  if ((direction > 0 && value_.page + 1 >= value_.pages) || (direction < 0 && !value_.page)) return false;
  request_.page = uint8_t(value_.page + (direction > 0 ? 1 : -1));
  return send(DetailAction::Metadata);
}
bool BookDetailSurface::pollDetail() {
  if (!live_) return false;
  if (!current()) {
    leaveDetail();
    return true;
  }
  if (pollOpen()) return true;
  if (lookupSuspended_) return false;
  if (transfer_ != DownloadStage::None) return pollTransfer();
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
  copyDetailField(DetailTextField::Sequence, candidate_.sequence);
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
  const bool keepNativeFailure =
      count_ && (scene_ == DetailScene::Missing || scene_ == DetailScene::OpenError) &&
      (candidate_.scene == DetailScene::Local || candidate_.scene == DetailScene::Remote ||
       candidate_.scene == DetailScene::Offline || candidate_.scene == DetailScene::OfflineRemote);
  const bool keepLocalPanel =
      keepNativeFailure ||
      (!pending_ && (scene_ == DetailScene::Menu || scene_ == DetailScene::Limited || scene_ == DetailScene::Consent) &&
       candidate_.scene == value_.scene);
  value_ = candidate_;
  value_.book.title.back() = value_.author.back() = value_.series.back() = value_.seriesKey.back() = 0;
  value_.description.back() = value_.sequence.back() = 0;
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
      if (value_.canUndo) appendDetailControl(C::Undo);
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
  if (transfer_ != DownloadStage::None) {
    transfer_ = DownloadStage::None;
    pending_ = false;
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
  const auto chosen = buttons_[focus_];
  if (pending_ && chosen.action != C::Back && chosen.action != C::Cancel && chosen.action != C::Keep &&
      chosen.action != C::Done)
    return;
  switch (chosen.action) {
    case C::Back:
    case C::Cancel:
    case C::Keep:
    case C::Done:
      backDetail();
      break;
    case C::More:
      opening_ = false;
      library_.retireOpen(request_.book);
      presentDetail(value_.canStatus || value_.canDownload || value_.canRemove ? DetailScene::Menu
                                                                               : DetailScene::Limited);
      break;
    case C::LocalOpen:
      openLocal();
      break;
    case C::Series:
      opening_ = false;
      library_.retireOpen(request_.book);
      library_.showCatalogSeries(value_.seriesKey);
      break;
    case C::Previous:
      pageDetail(-1);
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
      send(DetailAction::ChooseFile, value_.files[chosen.choice].choice);
      break;
    case C::CancelDownload:
      if (send(DetailAction::CancelDownload)) presentDetail(DetailScene::Canceling);
      break;
    case C::Retry:
      if (scene_ == DetailScene::OpenError) {
        openLocal();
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
