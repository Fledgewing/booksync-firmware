// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "DownloadSource.h"
#include "booksync/interface/TimeWidgets.h"
#include "booksync/storage/LifecycleJournal.h"
namespace booksync {
struct DustProof {
  uint64_t session = 0, generation = 0;
  std::array<uint8_t, 16> nonce{};
  bool known = false;
  bool operator==(const DustProof&) const = default;
};
struct DustSleepProof {
  uint64_t session = 0, generation = 0;
  uint8_t nonce[16]{};
  uint32_t checksum = 0, marker = 0;
};
DustSleepProof makeDustSleepProof(DustProof);
DustProof consumeDustSleepProof(DustSleepProof&, bool deepSleep);
struct DustClaim {
  uint64_t session = 0, bytes = 0;
  std::array<uint8_t, 16> nonce{};
  storage::SourceIdentity source{};
  storage::ScopeView scope;
  std::string_view path;
};
// Cold optional producer, borrowing its Root-owned metadata journal writer.
// Call with native opens, paint and other storage mutations excluded.
class DustCapture {
 public:
  using Entropy = bool (*)(void*, uint8_t*, size_t);
  DustCapture(storage::LifecycleJournal& journal, Entropy entropy, void* context)
      : journal_(journal), entropy_(entropy), context_(context) {}
  bool acquired(const DownloadSpec&);
  bool opened(std::string_view path);
  // Caller proves clean deep-sleep continuation; restore additionally checks
  // the immutable epoch's complete random nonce, not a journal ID or hash alone.
  bool restore(DustProof);
  void breakContinuity() {
    proof_.known = false;
    ++proof_.generation;
    state_ = TimeCardState::NotSaved;
  }
  void unavailable(storage::JournalResult);
  TimeCardState sourceState() const { return proof_.known ? TimeCardState::Ready : state_; }
  DustProof proof() const { return proof_; }
  bool select(DustProof expected, int64_t localDay, bool dayKnown, uint32_t pick);
  uint32_t pick() const { return pick_; }
  int64_t day() const { return day_; }
  bool dayKnown() const { return dayKnown_; }
  static bool validEpoch(const storage::JournalEntry&, DustProof);
  static bool decodeClaim(std::string_view, DustClaim&);

 private:
  storage::LifecycleJournal& journal_;
  Entropy entropy_;
  void* context_;
  storage::JournalEntry decodedEntry_{};
  DustClaim decodedClaim_{};
  DustProof proof_{};
  TimeCardState state_ = TimeCardState::NotSaved;
  int64_t day_ = 0;
  uint32_t pick_ = 0;
  bool dayKnown_ = false;
  // F09's largest decoded entry, reused by the optional cold worker.
  std::array<char, 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                       storage::LifecycleJournal::MaxCheckpoint>
      scratch_{};
  struct ClaimRef {
    uint64_t id = 0, hash = 0;
  };
  std::array<ClaimRef, 64> unopened_{};
  uint8_t unopenedCount_ = 0;
  bool startSession();
  bool checkpointEpoch(bool complete);
  bool startChange();
  bool finishChange();
};
static_assert(sizeof(DustCapture) <= 8 * 1024);
}  // namespace booksync
