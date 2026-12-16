// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Index.h"
#include "booksync/interface/Delivery.h"
#include "booksync/services/CatalogSource.h"
namespace booksync::storage {
// Durable F08 scope and process-local presentation identity are independent.
// Stable opaque server/account tokens own files across reboot; tickets only
// admit live work. A cache bucket hash is never identity or authorization.
// Uses F13's checksummed catalog-v2 index and F06 publication protocol.
struct ProjectionCheckpointScratch {
  std::array<uint8_t, 1408> bytes{};
};
struct ResumeObserver {
  void* context = nullptr;
  // False cancels without treating an intact saved checkpoint as corruption.
  bool (*progress)(void*, uint32_t done, uint32_t total) = nullptr;
  bool sample(uint32_t done, uint32_t total) const { return !progress || progress(context, done, total); }
};
class ProjectionStore {
 public:
  ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope);
  ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope, std::string_view domain,
                  ProjectionCheckpointScratch* checkpointScratch = nullptr);
  ProjectionStore(const ProjectionStore&) = delete;
  ProjectionStore& operator=(const ProjectionStore&) = delete;
  // Opt-in worker read lease; no UI owner retains an SD handle.
  bool retainReads(bool enabled = true);
  bool readsRetained() const { return retainReads_; }
  bool recover();
  bool matches(DeliveryTicket ticket) const;
  bool accepts(ScopeView scope) const;
  bool begin(bool preservePayload = false);
  bool stageRow(const CatalogRow&, const IndexRecord&, IndexReference&);
  bool appendReference(const IndexReference&);
  bool inventoryMatches(const IndexReference&, const CatalogRow&);
  bool metadataMatches(const IndexReference&, const CatalogRow&, bool& known);
  bool hasFingerprints() const { return index_.hasFingerprints(); }
  bool beginResume(CatalogCheckpoint&, CatalogRow& scratch, ResumeObserver = {});
  bool checkpoint(const CatalogCheckpoint&);
  bool retireStage();
  bool discardStage(bool activeToo = false);
  bool pending() const { return bool(catalog_); }
  bool append(const CatalogRow& catalog, const IndexRecord& row);
  bool commit(CatalogTotals totals = {});
  CatalogTotals totals() const { return totals_; }
  void cancel();
  bool read(BookKey key, CatalogRow& row);
  // Synchronous borrowed read window; never retained and must not overlap row.
  bool read(BookKey key, CatalogRow& row, void* scratch, size_t capacity);
  // Decode index and metadata in one checked pack read for foreground queries.
  bool readMetadata(BookKey, CatalogMetadata&, IndexRecord*, void* scratch, size_t capacity);
  bool readQuery(BookKey key, CatalogRow& row, IndexRecord& record, void* scratch, size_t capacity);
  // Sorted inventory lookup. Probe only alias bytes, then validate the complete
  // matching record before exposing transfer hints.
  bool findNumericAlias(std::string_view alias, CatalogRow& row);
  // Merge validated inventory hints while preserving metadata in caller-owned
  // transient storage. No scratch view survives this call.
  bool mergeFiles(CatalogRow&, void* scratch, size_t capacity);
  ~ProjectionStore() { cancel(); }
  Index& index() { return index_; }
  const Index& index() const { return index_; }
  ScopeView scope() const { return {server_.data(), account_.data()}; }
  bool exactStatus() const { return exactStatus_; }
  uint64_t cacheNamespace() const { return namespace_; }
  bool scanMetadata(CatalogMetadata& scratch, void* context, bool (*visit)(void*, uint32_t, const CatalogMetadata&));
  // A bounded worker slice. All handles close before returning to input/render.
  bool scanMetadataRange(uint32_t first, uint32_t count, CatalogMetadata&, IndexRecord&, void* references,
                         size_t referenceCapacity, void* stream, size_t streamCapacity, void* context,
                         bool (*visit)(void*, uint32_t, const CatalogMetadata&, const IndexRecord&));
  bool prepareMetadataSignature();
  bool metadataSignature(std::array<uint8_t, 32>& out) const;

 private:
  const uint32_t owner_;
  const uint64_t epoch_;
  std::array<char, 129> server_{}, account_{};
  uint64_t namespace_ = 0;
  bool scopeValid_ = false, inventoryOnly_ = false;
  // Stable path storage outlives Index. 10*96 bytes are object storage, never
  // copied onto a worker task stack or allocated per record.
  std::array<std::array<char, 96>, 12> paths_{};
  Index index_;
  FsFile catalog_, payload_, reading_;
  bool retainReads_ = false;
  uint8_t readingSlot_ = 2;
  bool closeReads();
  FsFile& packFile(uint8_t slot, FsFile& local);
  bool finishRead(FsFile&, bool valid);
  bool compact_ = false, writingCompact_ = false, compacting_ = false, writingWatermark_ = true;
  uint8_t packSlot_ = 0;
  uint64_t packEnd_ = 0;
  static constexpr uint64_t PackBit = uint64_t(1) << 63;
  static bool readCompactIndex(void*, const IndexReference&, IndexRecord&);
  bool readCompactRow(const IndexReference&, CatalogRow&, uint8_t* scratch = nullptr, size_t capacity = 512,
                      IndexRecord* record = nullptr);
  bool samePayload(const IndexReference&, const CatalogRow&, const IndexRecord&);
  bool sameIndexPayload(const IndexReference&, const IndexRecord&, size_t indexBytes);
  __attribute__((noinline)) bool fingerprints(const CatalogRow&, CatalogFingerprints&);
  bool openPack(bool truncate, uint64_t at = 0);
  bool flushPayload();
  CatalogTotals totals_{};
  uint32_t pendingGeneration_ = 0, pendingCount_ = 0;
  bool failed_ = false, exactStatus_ = false;
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  std::array<uint8_t, 32> metadataSignature_{}, pendingMetadataSignature_{};
  bool metadataSignatureKnown_ = false, pendingMetadataSignatureKnown_ = false;
  bool loadMetadataSignature();
  bool saveMetadataSignature();
#endif
  ProjectionCheckpointScratch* checkpointScratch_ = nullptr;
  std::unique_ptr<ProjectionCheckpointScratch> ownedCheckpoint_;
  bool prepareCheckpoint();
  bool validCatalog();
  bool openIndexWriter(Provenance, bool resume, uint32_t count = 0);
  static bool validStage(FsFile&, void*);
  PublishPaths stagePaths() const { return {paths_[7].data(), paths_[8].data(), paths_[9].data()}; }
};
static_assert(sizeof(ProjectionStore) <= 5 * 1024);
}  // namespace booksync::storage
