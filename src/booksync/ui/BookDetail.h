// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class DetailControl : uint8_t {
  LocalOpen,
  Download,
  More,
  Series,
  Previous,
  Back,
  Connect,
  Cancel,
  ChooseFile,
  CancelDownload,
  Retry,
  MarkRead,
  MarkUnread,
  Undo,
  Done,
  Keep,
  Remove
};
struct DetailButton {
  DetailControl action = DetailControl::Back;
  uint8_t choice = 0;
};
// Allocated once per foreground activity. No Library calls from paint accessors.
class BookDetailSurface {
 public:
  explicit BookDetailSurface(Library& library) : library_(library) {}
  auto enterDetail(BookKey) -> bool;
  auto leaveDetail() -> void;
  auto pollDetail() -> bool;
  auto suspendDetailLookup() -> void;
  auto pageDetail(int) -> bool;
  auto stepDetail(int) -> void;
  auto selectDetail(uint8_t) -> void;
  auto activateDetail() -> void;
  auto backDetail() -> void;
  bool live() const { return live_; }
  bool pending() const { return pending_; }
  uint8_t focus() const { return focus_; }
  uint8_t count() const { return count_; }
  DetailButton detailButton(uint8_t i) const { return i < count_ ? buttons_[i] : DetailButton{}; }
  DetailScene scene() const { return scene_; }
  const BookDetail& value() const { return value_; }

 private:
  Library& library_;
  BookDetail value_{}, candidate_{};
  DetailRequest request_{};
  std::array<DetailButton, 5> buttons_{};
  struct Return {
    DetailScene scene;
    uint8_t focus;
  };
  std::array<Return, 3> history_{};
  uint8_t focus_ = 0, count_ = 0, depth_ = 0;
  DetailScene scene_ = DetailScene::Offline;
  bool live_ = false, pending_ = false;
  inline static uint64_t nextRequest_ = 0;
  auto presentDetail(DetailScene, bool keepDetailCaller = true) -> void;
  auto controls() -> void;
  auto send(DetailAction, uint64_t = 0) -> bool;
  bool current() const;
  bool opening_ = false, lookupSuspended_ = false;
  uint64_t openSequence_ = 0;
  auto pollOpen() -> bool;
  enum class DownloadStage : uint8_t { None, Connecting, Choices, Active };
  DownloadStage transfer_ = DownloadStage::None;
  DownloadChoices choices_{};  // Same bounded public choices as Library lists; no new job owner.
  DownloadStatus job_{};
  uint64_t excludedJob_ = 0;
  bool canceling_ = false, cancelSent_ = false;
  auto pollTransfer() -> bool;
  auto transferAction(DetailAction, uint64_t) -> bool;
  auto presentTransfer(DetailScene) -> void;
  auto openLocal() -> void;
};
static_assert(sizeof(BookDetailSurface) <= 8192);
}  // namespace booksync
