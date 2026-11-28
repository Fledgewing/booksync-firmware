// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>

#include "DustCapture.h"
#include "PersonalReading.h"
#include "booksync/interface/Dust.h"
#include "booksync/reader/Capture.h"
#include "booksync/storage/Index.h"
#include "booksync/storage/SourceFile.h"
namespace booksync {
// One optional fixed workspace per requested Home lifetime. Native F09 and
// device index reads, source verification and F39 ranking happen only on tick.
class DustWorker final : public PersonalReadingSource {
 public:
  static constexpr unsigned MaxPool = 64;
  DustWorker(storage::Index& index, storage::PublishPaths history,
             storage::PublishPaths openings = {"/.booksync/reader.journal", "/.booksync/reader.journal.tmp",
                                               "/.booksync/reader.journal.bak"})
      : index_(index), history_(history), nativeHistory_(openings) {}
  void begin(DustCapture*, ClockStatus);
  bool tick(ClockStatus);
  void retire();
  bool busy() const { return nextPending_ || stage_ != Stage::Done; }
  const DustWidget& result() const { return result_; }
  void copyDustPublication(ClockStatus, DustWidget&) const;
  bool queueNext(uint64_t token);
  ReadingScope owner() const override { return {}; }
  PersonalState availability(PersonalKind) const override;
  PersonalStep read(PersonalKind, uint32_t, PersonalRecord&) override;
  PersonalStep find(PersonalKind, std::string_view, uint32_t&) override;
  static bool fileAge(uint32_t packed, ClockStatus, uint32_t& days);

 private:
  struct Ref {
    uint64_t id = 0, hash = 0;
  };
  struct Candidate {
    uint64_t bytes = 0, hash = 0, claim = 0;
    uint32_t ordinal = 0, modified = 0;
  };
  enum class Stage : uint8_t { Done, Journal, NativeJournal, Index, OpenCheck, Verify, Rank };
  storage::Index& index_;
  storage::LifecycleJournal history_, nativeHistory_;
  DustCapture* capture_ = nullptr;
  DustProof proof_{};
  Provenance provenance_{};
  ClockStatus clock_{};
  DustWidget result_{};
  std::array<Ref, MaxPool> claims_{}, openings_{};
  std::array<Candidate, MaxPool> pool_{};
  std::array<char, 5504> scratch_{};
  storage::IndexRecord row_{};
  storage::JournalEntry decodedEntry_{};
  DustClaim decodedClaim_{};
  reader::OpenCapture decodedOpening_{};
  std::unique_ptr<storage::SourceFile> verifier_;
  std::array<PersonalReadingSource*, 1> sources_{{this}};
  PersonalReading selector_{sources_.data(), 1};
  uint64_t after_ = 0, totalBytes_ = 0, claimBytes_ = 0, claimId_ = 0;
  uint32_t rowOrdinal_ = 0, collisions_ = 0, selectedPick_ = 0;
  uint16_t claimsCount_ = 0, observedClaims_ = 0, poolCount_ = 0, openingsCount_ = 0, openingPosition_ = 0;
  int64_t day_ = 0;
  bool dayKnown_ = false, nextPending_ = false, unproven_ = false;
  Stage stage_ = Stage::Done;
  static inline uint64_t nextToken_ = 0;
  static uint64_t pathHash(std::string_view);
  bool unchanged() const;
  bool fail(TimeCardState);
  bool entry(uint64_t, storage::JournalEntry&);
  bool finishPool();
  bool prepareVerifier(const DustClaim&);
  bool tickJournal();
  bool tickNativeJournal();
  bool tickIndex();
  bool tickOpenCheck();
  bool tickVerify();
  bool tickRank(ClockStatus);
};
static_assert(sizeof(DustWorker) <= 24 * 1024);
}  // namespace booksync
