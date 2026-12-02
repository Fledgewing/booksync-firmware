// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Finish.h"
#include "booksync/interface/BookStatus.h"
#include "booksync/services/CatalogSource.h"
namespace booksync {
// Private Library resolution. Proof/position bytes are opaque to this service;
// the plugin must supply an exact saved book and an actual closed native
// position, or prove that no native position exists. No fabricated capture.
struct BookStatusPlan {
  std::array<std::array<char, 192>, 3> paths{};
  std::array<char, 128> document{};
  std::array<char, 1024> proof{};
  std::array<char, 4096> position{};
  std::array<char, 11> day{};
  uint16_t proofBytes = 0, positionBytes = 0;
  FinishValues before{};
  storage::ScopeView scope{};
  storage::PublishPaths journalPaths() const { return {paths[0].data(), paths[1].data(), paths[2].data()}; }
};
struct BookStatusPosition {
  std::string_view locator;
  double fraction = 0;
  uint64_t at = 0;
};
class BookStatusSource {
 public:
  virtual ~BookStatusSource() = default;
  virtual bool supports(ReadingStatus) const { return false; }
  virtual bool prepare(storage::ScopeView, const CatalogRow&, BookStatusPlan&) = 0;
  // Exact native completion writeback, preserving position and other sidecars.
  // The durable F20 event is admitted first; false never reports local success.
  virtual bool apply(const BookStatusPlan&, ReadingStatus, uint64_t intent) = 0;
  virtual bool acceptsUndo(const BookStatusPlan&, const storage::JournalEntry&) { return false; }
  virtual bool readingStatusView(storage::ScopeView, const CatalogRow&, ReadingStatus&) { return false; }
  virtual bool admits(storage::ScopeView, const storage::JournalEntry&) { return false; }
  virtual bool applyFinish(storage::ScopeView, const storage::JournalEntry&, const FinishIntent&) { return false; }
  virtual bool position(storage::ScopeView, const storage::JournalEntry&, BookStatusPosition&) { return false; }
  virtual bool positionDelivered(storage::ScopeView, const storage::JournalEntry&) { return false; }
};
// One optional foreground allocation (<20 KiB) owns the reused F20 codecs and
// target proof. Too large for a render/worker stack, never allocated per poll.
class BookStatus final : private FinishPositionProof {
 public:
  explicit BookStatus(BookStatusSource& source) : source_(source) {}
  BookStatusResult execute(const BookStatusRequest&, storage::ScopeView, const CatalogRow&);
  const BookStatusResult& result() const { return result_; }
  bool readingStatusView(storage::ScopeView scope, const CatalogRow& row, ReadingStatus& status) {
    return source_.readingStatusView(scope, row, status);
  }
  bool held() const { return result_.held; }
  void retire(DeliveryTicket, uint64_t foreground = 0);
  BookStatusResult release(const BookStatusRequest&);

 private:
  BookStatusSource& source_;
  BookStatusPlan plan_{};
  std::array<char, 6000> scratch_{}, finishScratch_{};
  BookStatusResult result_{};
  bool delivered(const storage::JournalEntry&) const override {
    return false;
  }  // Admission never supplies remote proof.
  bool same(const BookStatusRequest&) const;
};
static_assert(sizeof(BookStatus) <= 20 * 1024);
}  // namespace booksync
