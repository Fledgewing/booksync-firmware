// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Library.h"
#include "Value.h"
#include "booksync/services/PositionPolicy.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/SourcePaths.h"
namespace booksync::posix {
class Progress final {
 public:
  explicit Progress(ReaderLibrary&);
  ~Progress();
  bool recover();
  void booksRoot(std::string_view);
  wire::Id command(std::string_view, const wire::Value&, wire::Id, wire::Value&);
  bool activate();
  void retry();
  bool observe(std::string_view document, std::string_view path) { return activate() && bind(document, path); }
  const storage::SourceIdentity& source() const { return source_; }

 private:
  ReaderLibrary& library_;
  storage::LifecycleJournal journal_{{"/progress", "/progress.tmp", "/progress.bak"}};
  std::array<std::array<char, 160>, 3> bindingPaths_{};
  storage::LifecycleJournal bindings_{{bindingPaths_[0].data(), bindingPaths_[1].data(), bindingPaths_[2].data()}};
  std::unique_ptr<SyncOwner> owner_;
  std::string account_, root_, path_, document_;
  std::string activePath_, activeDocument_, readerEpoch_;
  storage::SourceIdentity source_{};
  storage::SourcePaths paths_;
  storage::PositionRecord record_{};
  std::array<char, storage::PositionStore::MaxBytes> positionScratch_{};
  std::array<char, SyncOwner::ScratchBytes> ownerScratch_{}, bindingScratch_{};
  std::array<uint8_t, 8192> hashScratch_{};
  wire::Value payload_;
  wire::Value snapshotValue_;
  std::string snapshotBytes_;
  std::array<char, 36> ackProof_{};
  bool active_ = false;
  bool bind(std::string_view, std::string_view);
  bool loadRecord();
  bool pull();
  bool capture(const wire::Value&, wire::Id, bool, bool);
  wire::Id snapshot(wire::Value&);
  bool publishSnapshot();
  wire::Id point(wire::Value&, const storage::PositionValue&);
  std::string viewToken() const;
  wire::Id drain(wire::Value&, bool online);
  PhaseOutcome phase(const SyncWriterToken&, const PhaseRequest&);
  static PhaseOutcome phaseCall(void*, const SyncWriterToken&, const PhaseRequest&);
};
}  // namespace booksync::posix
