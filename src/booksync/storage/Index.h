// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "FilePublish.h"
#include "Identity.h"
#include "booksync/interface/Models.h"
namespace booksync::storage {
struct IndexRecord {
  SourceIdentity source{};  // Unknown until independently bound; never synthesized from a path.
  std::array<char, 1025> path{};
  std::array<char, 96> title{};
  uint32_t page = 0, pages = 0, seconds = 0;
  bool readingKnown = false, statsKnown = false, titleTruncated = false;
};
// Non-authoritative comparison summaries, selected atomically with references.
struct CatalogFingerprints {
  std::array<uint8_t, 32> inventory{}, metadata{};
  bool operator==(const CatalogFingerprints&) const = default;
};
struct IndexReference {
  uint64_t offset = 0, alias = 0;
  uint32_t rowHash = 0, indexHash = 0, bytes = 0;
  CatalogFingerprints fingerprints{};
};
// Worker-only, externally serialized. Data slots stream records, never a resident
// catalog. The small manifest is atomically published via F06 after data sync.
class Index {
 public:
  // Disk records and streaming iteration only; never an in-RAM row array.
  static constexpr uint32_t MaxBooks = 20000;
  static constexpr size_t RecordBytes = 1224;
  static constexpr size_t DataHeaderBytes = 40;
  static constexpr size_t ReferenceBytes = 96;
  Index(PublishPaths paths, const char* a, const char* b, bool catalogRecords = false)
      : catalogRecords_(catalogRecords), paths_(paths), slots_{a, b} {}
  ~Index();
  bool recover();
  bool begin(Provenance provenance);
  bool append(const IndexRecord& record);
  bool resume(Provenance, uint32_t count);
  bool flush();
  using CompactReader = bool (*)(void*, const IndexReference&, IndexRecord&);
  void compactReader(CompactReader reader, void* context) {
    compactReader_ = reader;
    compactContext_ = context;
  }
  bool appendReference(const IndexReference&);
  // Worker-only bounded bulk copy. Every consumer must decode/check each
  // reference before using it; no serialized bytes are cast to C++ records.
  bool copyReferenceBytes(void* buffer, size_t capacity);
  bool copyReferenceRange(uint32_t first, uint32_t count, void* buffer, size_t capacity);
  bool decodeReferenceBytes(const uint8_t* bytes, IndexReference& out) const;
  bool reference(BookKey, IndexReference&);
  bool findReference(uint64_t alias, IndexReference&, uint32_t* ordinal = nullptr);
  // Serialized worker lease only; every generation transition retires it.
  bool retainReads(bool enabled = true);
  bool compact() const { return compact_; }
  bool hasFingerprints() const { return fingerprints_; }
  bool pendingCompact() const { return pendingCompact_; }
  bool validatePending(bool (*)(void*, const IndexReference&), void*);
  bool commit();
  void cancel();
  // Hide rejected recovered bytes without deleting or repairing them. Used by
  // scoped projections so failed validation cannot leave a readable foreign index.
  void retire();
  bool read(BookKey key, IndexRecord& record);
  bool summary(BookKey key, BookRow& row);
  uint32_t count() const { return count_; }
  bool ready() const { return ready_; }
  Provenance provenance() const { return provenance_; }

 private:
  // Version 1 is the retained on-device index. Catalog version 2 additionally
  // permits an empty local path; remote aliases never masquerade as file paths.
  const bool catalogRecords_;
  PublishPaths paths_;
  const char* slots_[2];
  FsFile writing_, reading_;
  bool retainReads_ = false;
  FsFile& referenceFile(FsFile& local);
  bool finishReference(FsFile& file, bool valid);
  bool closeReads();
  Provenance provenance_{}, pending_{};
  uint32_t count_ = 0, pendingCount_ = 0;
  uint8_t slot_ = 1, pendingSlot_ = 0;
  bool ready_ = false, active_ = false, failed_ = false;
  bool compact_ = false, pendingCompact_ = false;
  bool fingerprints_ = false, pendingFingerprints_ = false;
  std::array<uint64_t, 2> referenceRange_{};
  bool referenceRangeKnown_ = false;
  bool referenceCursorAtHint_ = false;  // Retained file is exactly after the validated reference.
  uint32_t referenceHint_ = 0;          // One past the last exact ordinal; never identity.
  CompactReader compactReader_ = nullptr;
  void* compactContext_ = nullptr;
  static constexpr size_t LegacyReferenceBytes = 32;
  static bool decodeReference(const uint8_t*, IndexReference&, bool fingerprints);
  std::array<uint8_t, ReferenceBytes> scratch_{};
  using ReferenceBlock = std::array<uint8_t, 512>;
  static_assert(sizeof(ReferenceBlock) >= 2 * ReferenceBytes);
  // Worker-only SD transfer blocks. UI owners retain neither; internal
  // storage permits physical SD DMA. Owners are fallible, never per book.
  std::unique_ptr<ReferenceBlock> readingBlock_, writingBlock_;
  // The last checked alias shares the existing worker-only block. UI indexes
  // pay no resident cache cost; positional prefetch uses only the prefix.
  uint8_t* referenceCache() {
    return readingBlock_ ? readingBlock_->data() + readingBlock_->size() - ReferenceBytes : nullptr;
  }
  uint32_t cachedFirst_ = UINT32_MAX;
  uint16_t cachedCount_ = 0;
  size_t bufferedReferences_ = 0;
  bool readReference(FsFile&, uint32_t ordinal, IndexReference&);
  bool flushReferences();
  struct RecordScratch {
    alignas(IndexRecord) std::array<uint8_t, RecordBytes> bytes{};
  };
  // Compact catalog workers keep a 96-byte reference scratch. Legacy records and UI summaries
  // allocate 1224 bytes once per owner, never on the task stack or per row.
  std::unique_ptr<RecordScratch> recordScratch_;
  uint8_t* recordScratch();
  static bool validate(FsFile&, void*);
  bool fail(const char*);
};
// File-handle size varies by HAL. Keep the remaining persistent controls and
// wire scratch bounded; read-lease caches belong in the optional worker block.
static_assert(sizeof(Index) <= 2 * sizeof(FsFile) + 320);
}  // namespace booksync::storage
