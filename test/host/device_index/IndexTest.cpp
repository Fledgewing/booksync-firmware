#include "booksync/interface/Dust.h"
#include "booksync/interface/StatsWidgets.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <new>

#include "booksync/services/LayoutEditor.h"
#include "booksync/services/SdIndexSource.h"
namespace {
bool denyLayoutOwner = false;
unsigned layoutOwnerAllocations = 0;
bool denyScanOwner = false;
unsigned scanOwnerAllocations = 0;
bool denyNextOwner = false;
unsigned ownerAllocations = 0;
size_t largestOwner = 0;
}  // namespace
void* operator new(size_t bytes, const std::nothrow_t&) noexcept {
  ++ownerAllocations;
  if (bytes > largestOwner) largestOwner = bytes;
  if (denyNextOwner) {
    denyNextOwner = false;
    return nullptr;
  }
  if (bytes == sizeof(booksync::LayoutEditor)) {
    ++layoutOwnerAllocations;
    if (denyLayoutOwner) return nullptr;
  }
  if (bytes == sizeof(booksync::SdIndexSource)) {
    ++scanOwnerAllocations;
    if (denyScanOwner) return nullptr;
  }
  return ::operator new(bytes);
}

#include "booksync/interface/PersonalWidgets.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/services/DeviceIndex.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/PersonalReading.h"
#include "booksync/services/ReadModel.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
constexpr PublishPaths Paths{"/index", "/index.tmp", "/index.bak"};
class IndexTest : public testing::Test {
 protected:
  void SetUp() override { card = {}; }
  Index index{Paths, "/data-a", "/data-b"};
  IndexRecord record{};
  void row(unsigned n) {
    record = {};
    snprintf(record.path.data(), record.path.size(), "/books/%05u.epub", n);
    snprintf(record.title.data(), record.title.size(), "Synthetic %05u", n);
    record.source.book.bytes[0] = 1;
    record.source.edition.bytes[0] = 2;
    record.source.revision.bytes[0] = 3;
  }
  void publish(unsigned count, uint32_t generation = 1) {
    ASSERT_TRUE(index.begin({generation, 1, 7, 11}));
    for (unsigned n = 0; n < count; ++n) {
      row(n);
      ASSERT_TRUE(index.append(record));
    }
    ASSERT_TRUE(index.commit());
  }
};
TEST_F(IndexTest, SequentialCompactJoinsReadOneReferenceAndSparseQueriesKeepExactFallback) {
  for (bool descending : {false, true}) {
    card = {};
    Index compact{Paths, "/data-a", "/data-b", true};
    compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
    ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
    for (unsigned n = 0; n < 100; ++n) {
      const auto alias = descending ? 1000 - 3 * n : 1 + 3 * n;
      ASSERT_TRUE(compact.appendReference({n, alias, 1, 2, 30}));
    }
    ASSERT_TRUE(compact.commit());
    compact.retainReads();
    const auto before = card.bytesRead;
    const auto reads = std::count(card.events.begin(), card.events.end(), "read");
    IndexReference ref;
    for (unsigned n = 0; n < 100; ++n) {
      const auto alias = descending ? 1000 - 3 * n : 1 + 3 * n;
      uint32_t ordinal = 999;
      ASSERT_TRUE(compact.findReference(alias, ref, &ordinal));
      EXPECT_EQ(ref.alias, alias);
      EXPECT_EQ(ordinal, n);
    }
    EXPECT_EQ(card.bytesRead - before, 100u * 96);
    EXPECT_EQ(std::count(card.events.begin(), card.events.end(), "read") - reads,
              100);  // One exact reference per join; the proven cursor avoids seeks.
    EXPECT_FALSE(compact.findReference(2, ref));
    ASSERT_TRUE(compact.findReference(descending ? 850 : 151, ref));
    EXPECT_EQ(ref.alias, descending ? 850u : 151u);
    ASSERT_TRUE(compact.begin({2, 1, 7, 12}));
    ASSERT_TRUE(compact.appendReference({0, 10000, 3, 4, 50}));
    ASSERT_TRUE(compact.commit());
    ASSERT_TRUE(compact.findReference(10000, ref));
    EXPECT_EQ(ref.bytes, 50u);
    EXPECT_FALSE(compact.findReference(151, ref));
  }
}
TEST_F(IndexTest, RetainedForwardReferencesConsumeTheProvenCursorWithoutSeeking) {
  constexpr unsigned count = 10020;
  for (const bool descending : {false, true}) {
    card = {};
    Index compact{Paths, "/data-a", "/data-b", true};
    compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
    ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
    const auto alias = [descending](unsigned n) { return descending ? 2000000u - n * 97u : 1001u + n * 97u; };
    for (unsigned n = 0; n < count; ++n) ASSERT_TRUE(compact.appendReference({n, alias(n), 1, 2, 30}));
    ASSERT_TRUE(compact.commit());
    compact.retainReads(true);
    IndexReference ref;
    ASSERT_TRUE(compact.findReference(alias(0), ref));
    card.events.clear();
    const auto bytes = card.bytesRead;
    for (unsigned n = 1; n < count; ++n) {
      uint32_t ordinal = UINT32_MAX;
      ASSERT_TRUE(compact.findReference(alias(n), ref, &ordinal));
      EXPECT_EQ(ordinal, n);
      EXPECT_EQ(ref.offset, n);
      // Repeated cache hits must not invalidate or advance the physical cursor.
      ASSERT_TRUE(compact.findReference(alias(n), ref));
      ASSERT_TRUE(compact.reference({compact.provenance(), n}, ref));
    }
    EXPECT_EQ(card.bytesRead - bytes, (count - 1u) * 96u);
    const auto seeks = std::count(card.events.begin(), card.events.end(), "seek");
    RecordProperty(descending ? "descendingForwardSeeks" : "ascendingForwardSeeks", seeks);
    EXPECT_EQ(seeks, 0);
    compact.retainReads(false);
  }
}
TEST_F(IndexTest, PositionalProbePreservesAliasCacheButRetiresTheCursorProof) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (unsigned n = 0; n < 8; ++n) ASSERT_TRUE(compact.appendReference({n * 100u, 1u + n * 97u, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads(true);
  IndexReference ref;
  ASSERT_TRUE(compact.findReference(98, ref));
  ASSERT_TRUE(compact.reference({compact.provenance(), 6}, ref));
  const auto bytes = card.bytesRead;
  ASSERT_TRUE(compact.findReference(98, ref));
  EXPECT_EQ(ref.offset, 100u);
  EXPECT_EQ(card.bytesRead, bytes);  // Alias reuse remains valid after the positional probe.
  card.events.clear();
  uint32_t ordinal = UINT32_MAX;
  ASSERT_TRUE(compact.findReference(195, ref, &ordinal));
  EXPECT_EQ(ref.offset, 200u);
  EXPECT_EQ(ordinal, 2u);
  EXPECT_EQ(std::count(card.events.begin(), card.events.end(), "seek"), 1);
  card.events.clear();
  ASSERT_TRUE(compact.findReference(292, ref));
  EXPECT_EQ(ref.offset, 300u);
  EXPECT_EQ(std::count(card.events.begin(), card.events.end(), "seek"), 0);
}
TEST_F(IndexTest, MissingAndDamagedProbesCannotLeaveASequentialCursorProof) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (unsigned n = 0; n < 8; ++n) ASSERT_TRUE(compact.appendReference({n * 100u, 1u + n * 97u, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads(true);
  IndexReference ref;
  ASSERT_TRUE(compact.findReference(98, ref));
  EXPECT_FALSE(compact.findReference(200, ref));
  uint32_t ordinal = UINT32_MAX;
  ASSERT_TRUE(compact.findReference(195, ref, &ordinal));
  EXPECT_EQ(ordinal, 2u);
  auto& damaged = card.files["/data-a"][Index::DataHeaderBytes + 3 * 96 + 95];
  damaged ^= 1;
  EXPECT_FALSE(compact.findReference(292, ref));
  damaged ^= 1;
  card.events.clear();
  ASSERT_TRUE(compact.findReference(292, ref, &ordinal));
  EXPECT_EQ(ordinal, 3u);
  EXPECT_EQ(ref.offset, 300u);
  EXPECT_GT(std::count(card.events.begin(), card.events.end(), "seek"), 0);
  compact.retainReads(false);
  compact.retainReads(true);
  card.events.clear();
  ASSERT_TRUE(compact.findReference(389, ref));
  EXPECT_EQ(ref.offset, 400u);
  EXPECT_GT(std::count(card.events.begin(), card.events.end(), "seek"), 0);
}
TEST_F(IndexTest, ReverseCensusReusesReferenceBlocksInsteadOfReadingTwicePerBook) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (unsigned n = 0; n < 10020; ++n) ASSERT_TRUE(compact.appendReference({n, uint64_t(n) + 1, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads();
  const auto before = card.bytesRead;
  for (unsigned n = 10020; n > 0; --n) {
    IndexReference ref;
    ASSERT_TRUE(compact.findReference(n, ref));
    EXPECT_EQ(ref.alias, n);
  }
  EXPECT_LE(card.bytesRead - before, 10020u * 96u + 5u * 512u);
}
TEST_F(IndexTest, FingerprintsSurvivePublicationAndLegacyCompactReferencesRemainReadable) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  IndexReference reference{100, 41, 1, 2, 30};
  reference.fingerprints.inventory.fill(0x71);
  reference.fingerprints.metadata.fill(0xc9);
  ASSERT_TRUE(compact.appendReference(reference));
  ASSERT_TRUE(compact.commit());
  Index recovered{Paths, "/data-a", "/data-b", true};
  ASSERT_TRUE(recovered.recover());
  ASSERT_TRUE(recovered.hasFingerprints());
  IndexReference read;
  ASSERT_TRUE(recovered.reference({recovered.provenance(), 0}, read));
  EXPECT_EQ(read.fingerprints, reference.fingerprints);
  // Rebuild a genuine prior-version map: 32-byte records and checked headers.
  auto seal = [](std::string& bytes, size_t end) {
    uint32_t hash = 2166136261u;
    for (size_t n = 0; n < end; ++n) hash = (hash ^ uint8_t(bytes[n])) * 16777619u;
    for (size_t n = 0; n < 4; ++n) bytes[end + n] = char(hash >> (8 * n));
  };
  auto& manifest = card.files.at("/index");
  auto& data = card.files.at("/data-a");
  manifest[3] = data[3] = '4';
  manifest[36] = data[28] = 32;
  seal(manifest, 44);
  seal(data, 36);
  data.resize(40 + 32);
  auto oldReference = data.substr(40);
  seal(oldReference, 28);
  data.replace(40, 32, oldReference);
  Index legacy{Paths, "/data-a", "/data-b", true};
  ASSERT_TRUE(legacy.recover());
  EXPECT_FALSE(legacy.hasFingerprints());
  ASSERT_TRUE(legacy.reference({legacy.provenance(), 0}, read));
  EXPECT_EQ(read.alias, 41u);
  EXPECT_EQ(read.bytes, 30u);
  EXPECT_EQ(read.fingerprints, CatalogFingerprints{});
}
TEST_F(IndexTest, ShuffledNumericJoinsUseValidatedInterpolationAndOverflowSafeFallback) {
  for (const bool descending : {false, true}) {
    card = {};
    Index compact{Paths, "/data-a", "/data-b", true};
    compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
    ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
    for (unsigned n = 0; n < 10020; ++n)
      ASSERT_TRUE(compact.appendReference({n, descending ? UINT64_MAX - n : uint64_t(n) + 1, 1, 2, 30}));
    ASSERT_TRUE(compact.commit());
    const auto before = card.bytesRead;
    for (unsigned n = 0; n < 10020; ++n) {
      const auto position = (n * 7919u) % 10020u;
      const auto alias = descending ? UINT64_MAX - position : uint64_t(position) + 1;
      IndexReference ref;
      uint32_t ordinal = UINT32_MAX;
      ASSERT_TRUE(compact.findReference(alias, ref, &ordinal));
      EXPECT_EQ(ordinal, position);
      EXPECT_EQ(ref.alias, alias);
    }
    EXPECT_LE(card.bytesRead - before, 2u * 10020u * 96u + 192u);
    ASSERT_TRUE(compact.begin({2, 1, 7, 12}));
    for (const uint64_t alias : {uint64_t(1), uint64_t(2), UINT64_MAX - 1})
      ASSERT_TRUE(compact.appendReference({0, alias, 3, 4, 50}));
    ASSERT_TRUE(compact.commit());
    IndexReference ref;
    ASSERT_TRUE(compact.findReference(UINT64_MAX - 1, ref));
    EXPECT_EQ(ref.bytes, 50u);
    ASSERT_TRUE(compact.findReference(2, ref));
    EXPECT_FALSE(compact.findReference(UINT64_MAX - 2, ref));
  }
}
TEST_F(IndexTest, GappedShuffledNumericJoinsRefineTheValidatedBracket) {
  constexpr unsigned count = 10020;
  const auto value = [](unsigned n) { return uint64_t(1) + n + (n / 17) * 3 + (n / 613) * 19; };
  for (const bool descending : {false, true}) {
    card = {};
    Index compact{Paths, "/data-a", "/data-b", true};
    compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
    ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
    for (unsigned n = 0; n < count; ++n) {
      const auto alias = descending ? UINT64_MAX - value(n) : value(n);
      ASSERT_TRUE(compact.appendReference({n, alias, 1, 2, 30}));
    }
    ASSERT_TRUE(compact.commit());
    const auto before = card.bytesRead;
    for (unsigned n = 0; n < count; ++n) {
      const auto position = (n * 7919u) % count;
      const auto alias = descending ? UINT64_MAX - value(position) : value(position);
      IndexReference ref;
      uint32_t ordinal = UINT32_MAX;
      ASSERT_TRUE(compact.findReference(alias, ref, &ordinal));
      EXPECT_EQ(ordinal, position);
      EXPECT_EQ(ref.alias, alias);
    }
    // Includes the speculative sequential probe and both initial endpoints.
    RecordProperty(descending ? "descendingReferenceBytes" : "ascendingReferenceBytes", card.bytesRead - before);
    EXPECT_LE(card.bytesRead - before, 6u * count * 96u + 192u);
    IndexReference ref;
    EXPECT_FALSE(compact.findReference(descending ? UINT64_MAX - 18 : 18, ref));
  }
}
TEST_F(IndexTest, ReverseRepeatedGappedJoinsDoNotRepeatTheReferenceSearchAfterAPositionalProbe) {
  constexpr unsigned count = 10020;
  const auto value = [](unsigned n) { return uint64_t(1) + uint64_t(n) * n * 97 + n * 13; };
  for (const bool descending : {false, true}) {
    card = {};
    Index compact{Paths, "/data-a", "/data-b", true};
    compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
    ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
    for (unsigned n = 0; n < count; ++n) {
      const auto alias = descending ? UINT64_MAX - value(n) : value(n);
      IndexReference reference{n, alias, 1, 2, 30};
      reference.fingerprints.inventory.fill(uint8_t(n % 251));
      reference.fingerprints.metadata.fill(uint8_t((n + 17) % 251));
      ASSERT_TRUE(compact.appendReference(reference));
    }
    ASSERT_TRUE(compact.commit());
    compact.retainReads(true);
    const auto before = card.bytesRead;
    for (unsigned n = 0; n < count; ++n) {
      const auto position = count - 1 - n;
      const auto alias = descending ? UINT64_MAX - value(position) : value(position);
      IndexReference found, positional;
      uint32_t ordinal = UINT32_MAX;
      ASSERT_TRUE(compact.findReference(alias, found, &ordinal));
      EXPECT_EQ(ordinal, position);
      EXPECT_EQ(found.alias, alias);
      EXPECT_EQ(found.fingerprints.inventory[0], position % 251);
      EXPECT_EQ(found.fingerprints.metadata[31], (position + 17) % 251);
      // Metadata restore and append can revisit the same alias around a
      // different positional-reuse probe in the current immutable generation.
      ASSERT_TRUE(compact.reference({compact.provenance(), n}, positional));
      ASSERT_TRUE(compact.findReference(alias, found, &ordinal));
      EXPECT_EQ(ordinal, position);
      EXPECT_EQ(found.alias, alias);
      // Positional prefetch must never overwrite the cached alias/fingerprints.
      EXPECT_EQ(found.fingerprints.inventory[0], position % 251);
      EXPECT_EQ(found.fingerprints.metadata[31], (position + 17) % 251);
    }
    RecordProperty(descending ? "descendingRepeatedBytes" : "ascendingRepeatedBytes", card.bytesRead - before);
    EXPECT_LE(card.bytesRead - before, 2u * count * 96u + 8u * 96u);
    compact.retainReads(false);
  }
}
TEST_F(IndexTest, ValidatedReferenceCacheRetiresWithItsLeaseAndGeneration) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  ASSERT_TRUE(compact.appendReference({100, 1, 1, 2, 30}));
  ASSERT_TRUE(compact.appendReference({200, 3, 3, 4, 40}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads(true);
  IndexReference ref;
  uint32_t ordinal = UINT32_MAX;
  ASSERT_TRUE(compact.findReference(3, ref, &ordinal));
  const auto warm = card.bytesRead;
  ASSERT_TRUE(compact.findReference(3, ref, &ordinal));
  EXPECT_EQ(ref.offset, 200u);
  EXPECT_EQ(ordinal, 1u);
  EXPECT_EQ(card.bytesRead, warm);
  compact.retainReads(false);
  compact.retainReads(true);
  ASSERT_TRUE(compact.findReference(3, ref, &ordinal));
  EXPECT_GT(card.bytesRead, warm);
  ASSERT_TRUE(compact.begin({2, 1, 7, 12}));
  ASSERT_TRUE(compact.appendReference({900, 3, 5, 6, 70}));
  ASSERT_TRUE(compact.commit());
  ASSERT_TRUE(compact.findReference(3, ref, &ordinal));
  EXPECT_EQ(ref.offset, 900u);
  EXPECT_EQ(ref.bytes, 70u);
  EXPECT_EQ(ordinal, 0u);
  compact.retire();
  EXPECT_FALSE(compact.findReference(3, ref, &ordinal));
}
TEST_F(IndexTest, CorruptDirectionalCandidateCannotBeIgnoredByAFallback) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (const unsigned alias : {1, 3, 9, 18, 1000}) ASSERT_TRUE(compact.appendReference({0, alias, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads(true);
  IndexReference ref;
  ASSERT_TRUE(compact.findReference(1, ref));
  card.files["/data-a"][Index::DataHeaderBytes + 32 + 31] ^= 1;
  uint32_t ordinal = UINT32_MAX;
  EXPECT_FALSE(compact.findReference(1000, ref, &ordinal));
  EXPECT_EQ(ordinal, UINT32_MAX);
}
TEST_F(IndexTest, FailedReadRetiresTheCachedReferenceBeforeAReaderReopens) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (const unsigned alias : {1, 3, 9, 18, 1000}) ASSERT_TRUE(compact.appendReference({0, alias, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  compact.retainReads(true);
  IndexReference ref;
  ASSERT_TRUE(compact.findReference(1, ref));
  card.files["/data-a"][Index::DataHeaderBytes + 32 + 31] ^= 1;
  EXPECT_FALSE(compact.findReference(1000, ref));
  card.files["/data-a"][Index::DataHeaderBytes + 32 + 31] ^= 1;
  ASSERT_TRUE(compact.reference({compact.provenance(), 2}, ref));
  const auto before = card.bytesRead;
  ASSERT_TRUE(compact.findReference(1, ref));
  EXPECT_GT(card.bytesRead, before);
}
TEST_F(IndexTest, FailedReferenceCloseCannotPublishAnOrdinal) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  ASSERT_TRUE(compact.appendReference({100, 1, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  card.events.clear();
  IndexReference ref;
  ASSERT_TRUE(compact.findReference(1, ref));
  const auto close = std::find(card.events.begin(), card.events.end(), "close");
  ASSERT_NE(close, card.events.end());
  const int closeEvent = int(close - card.events.begin());
  ASSERT_TRUE(compact.recover());
  card.events.clear();
  card.fail = closeEvent;
  uint32_t ordinal = UINT32_MAX;
  EXPECT_FALSE(compact.findReference(1, ref, &ordinal));
  EXPECT_EQ(ordinal, UINT32_MAX);
}
TEST_F(IndexTest, InterpolatedBracketRejectsACorruptProbeWithoutPublishingAnOrdinal) {
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader([](void*, const IndexReference&, IndexRecord&) { return true; }, nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  for (const unsigned alias : {1, 3, 9, 18, 1000}) ASSERT_TRUE(compact.appendReference({0, alias, 1, 2, 30}));
  ASSERT_TRUE(compact.commit());
  card.files["/data-a"][Index::DataHeaderBytes + 32 + 31] ^= 1;
  IndexReference ref;
  uint32_t ordinal = UINT32_MAX;
  EXPECT_FALSE(compact.findReference(18, ref, &ordinal));
  EXPECT_EQ(ordinal, UINT32_MAX);
}
TEST_F(IndexTest, CompactReferencesKeepSmallOwnerAndSummaryDecodesWithoutCorruptingNextReference) {
  // Two retained compact indexes must not each reserve a legacy record buffer.
  static_assert(sizeof(Index) < 512);
  Index compact{Paths, "/data-a", "/data-b", true};
  compact.compactReader(
      [](void*, const IndexReference& ref, IndexRecord& out) {
        out = {};
        snprintf(out.title.data(), out.title.size(), "Alias %llu", static_cast<unsigned long long>(ref.alias));
        return true;
      },
      nullptr);
  ASSERT_TRUE(compact.begin({1, 1, 7, 11}));
  ASSERT_TRUE(compact.appendReference({100, 41, 1, 2, 30}));
  ASSERT_TRUE(compact.appendReference({130, 42, 3, 4, 40}));
  ASSERT_TRUE(compact.commit());
  BookRow summary;
  ASSERT_TRUE(compact.summary({compact.provenance(), 0}, summary));
  EXPECT_STREQ(summary.title.data(), "Alias 41");
  IndexReference ref;
  ASSERT_TRUE(compact.reference({compact.provenance(), 1}, ref));
  EXPECT_EQ(ref.alias, 42u);
  ASSERT_TRUE(compact.summary({compact.provenance(), 1}, summary));
  EXPECT_STREQ(summary.title.data(), "Alias 42");
  EXPECT_FALSE(compact.summary({compact.provenance(), 2}, summary));
}
TEST_F(IndexTest, TenThousandBooksAndWarmWindowNeverLoadCatalog) {
  publish(10000);
  Index warm{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(warm.recover());
  EXPECT_EQ(warm.count(), 10000u);
  card.events.clear();
  ReadModel model{warm};
  ASSERT_TRUE(model.materialize({9980, 24, 16384}));
  const auto before = card.events.size();
  auto value = model.window();
  EXPECT_EQ(value.count, 20);
  EXPECT_STREQ(value.rows[0].title.data(), "Synthetic 09980");
  EXPECT_EQ(value.provenance.generation, 1u);
  EXPECT_EQ(value.provenance.capture, 11u);
  for (int i = 0; i < 100; ++i) EXPECT_EQ(model.window().count, 20);
  EXPECT_EQ(card.events.size(), before);
  EXPECT_LE(value.bytes, 16384u);
  EXPECT_LE(sizeof(ReadModel), 16384u);
}
TEST_F(IndexTest, RejectBudgetBeforeAnyReadAndChargeFailures) {
  publish(1);
  ReadModel model{index};
  card.events.clear();
  EXPECT_FALSE(model.materialize({0, 25, 16384}));
  EXPECT_FALSE(model.materialize({0, 1, 1}));
  EXPECT_TRUE(card.events.empty());
  card.files["/data-a"][100] ^= 1;
  EXPECT_FALSE(model.materialize({0, 1, 16384}));
  EXPECT_EQ(model.window().availability, Availability::Unavailable);
  EXPECT_GT(model.window().bytes, 0u);
}
TEST_F(IndexTest, InterruptedGenerationKeepsPublishedSnapshot) {
  publish(2);
  ASSERT_TRUE(index.begin({2, 1, 7, 11}));
  row(8);
  ASSERT_TRUE(index.append(record));
  Index restarted{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(restarted.recover());
  EXPECT_EQ(restarted.provenance().generation, 1u);
  EXPECT_EQ(restarted.count(), 2u);
}
TEST_F(IndexTest, PublicationCutsRecoverCompleteGeneration) {
  publish(2);
  const auto seed = card;
  ASSERT_TRUE(index.begin({2, 1, 7, 12}));
  row(3);
  ASSERT_TRUE(index.append(record));
  card.events.clear();
  ASSERT_TRUE(index.commit());
  const auto steps = card.events.size();
  for (size_t cut = 0; cut < steps; ++cut) {
    card = seed;
    Index writing{Paths, "/data-a", "/data-b"};
    ASSERT_TRUE(writing.recover());
    ASSERT_TRUE(writing.begin({2, 1, 7, 12}));
    row(3);
    ASSERT_TRUE(writing.append(record));
    card.events.clear();
    card.stop = static_cast<int>(cut);
    try {
      writing.commit();
    } catch (PowerCut&) {
    }
    card.restart();
    Index recovered{Paths, "/data-a", "/data-b"};
    ASSERT_TRUE(recovered.recover()) << cut;
    EXPECT_TRUE(recovered.provenance().generation == 1 || recovered.provenance().generation == 2);
    EXPECT_EQ(recovered.count(), recovered.provenance().generation == 1 ? 2u : 1u);
  }
}
TEST_F(IndexTest, InvalidationAndSubscriptionDoNotRepaintOrRead) {
  publish(3);
  ReadModel model{index};
  ASSERT_TRUE(model.materialize({0, 2, 16384}));
  auto old = model.window();
  auto subscription = model.subscribe();
  card.events.clear();
  model.invalidate(Invalidation::Capture);
  EXPECT_TRUE(model.changed(subscription));
  EXPECT_FALSE(model.changed(subscription));
  EXPECT_TRUE(model.window().stale);
  EXPECT_EQ(old.count, 2);
  EXPECT_FALSE(old.stale);
  EXPECT_TRUE(card.events.empty());
  model.retire(subscription);
  model.invalidate(Invalidation::Files);
  EXPECT_FALSE(model.changed(subscription));
}
TEST_F(IndexTest, StaleGenerationAndAccountCannotResolveOpen) {
  publish(2);
  ReadModel model{index};
  ASSERT_TRUE(model.materialize({0, 2, 16384}));
  auto key = model.window().rows[0].key;
  ASSERT_TRUE(index.read(key, record));
  EXPECT_STREQ(record.path.data(), "/books/00000.epub");
  publish(1, 2);
  EXPECT_FALSE(index.read(key, record));
  EXPECT_FALSE(index.begin({3, 2, 7, 11}));
}
TEST_F(IndexTest, FailedOrOversizedScanDoesNotPublishEmptySuccess) {
  publish(1);
  ASSERT_TRUE(index.begin({2, 1, 7, 11}));
  row(1);
  record.path.fill('x');
  EXPECT_FALSE(index.append(record));
  EXPECT_FALSE(index.commit());
  Index warm{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(warm.recover());
  EXPECT_EQ(warm.count(), 1u);
}
}  // namespace
namespace {
TEST_F(IndexTest, WorkerColdAndWarmScansBoundEveryTick) {
  ReadModel model{index};
  DeviceIndex worker{index, model};
  struct Synthetic {
    unsigned n = 0;
  } state;
  IndexSource source{[](void* p, IndexRecord& r) {
                       auto& n = static_cast<Synthetic*>(p)->n;
                       if (n == 10000) return ScanStep::End;
                       r = {};
                       snprintf(r.path.data(), r.path.size(), "/books/%05u.epub", n);
                       snprintf(r.title.data(), r.title.size(), "Synthetic %05u", n++);
                       return ScanStep::Record;
                     },
                     &state};
  for (unsigned generation = 1; generation <= 2; ++generation) {
    state.n = 0;
    ASSERT_TRUE(worker.start(source, {generation, 1, 7, 11}));
    unsigned ticks = 0;
    while (worker.busy()) {
      ASSERT_TRUE(worker.tick());
      EXPECT_LE(worker.lastWork(), 16);
      ++ticks;
    }
    EXPECT_EQ(ticks, 626u);
    EXPECT_EQ(index.count(), 10000u);
    EXPECT_TRUE(model.materialize({0, 24, 16384}));
    EXPECT_EQ(model.window().count, 24);
  }
}
TEST_F(IndexTest, FullOrReadOnlyCardPreservesCurrent) {
  publish(2);
  for (bool readonly : {false, true}) {
    card.readOnly = readonly;
    card.full = !readonly;
    EXPECT_FALSE(index.begin({2, 1, 7, 11}));
    card.readOnly = false;
    card.full = false;
    Index warm{Paths, "/data-a", "/data-b"};
    ASSERT_TRUE(warm.recover());
    EXPECT_EQ(warm.count(), 2u);
  }
}
TEST_F(IndexTest, MissingDataSelectsBackupWithoutMutation) {
  publish(2);
  publish(3, 2);
  card.files.erase("/data-b");
  Index warm{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(warm.recover());
  EXPECT_EQ(warm.count(), 2u);
  EXPECT_EQ(warm.provenance().generation, 1u);
}
}  // namespace
namespace {
TEST_F(IndexTest, FiftyThousandHistoryVisitsUse197BoundedWindowsAndPublishOnce) {
  publish(10000);
  ReadModel model{index};
  ASSERT_TRUE(model.materialize({0, 24, 16384}));
  auto subscription = model.subscribe();
  struct History {
    unsigned n = 0;
    char path[64]{};
  } history;
  HistorySource source{[](void* p, ReadingVisit& v) {
                         auto& h = *static_cast<History*>(p);
                         if (h.n == 50000) return HistoryStep::End;
                         snprintf(h.path, sizeof(h.path), "/books/%05u.epub", h.n % 10000);
                         v.source.book.bytes[0] = 1;
                         v.source.edition.bytes[0] = 2;
                         v.source.revision.bytes[0] = 3;
                         v.path = h.path;
                         v.sample = {};
                         v.sample.page = h.n;
                         v.sample.pages = 50000;
                         v.sample.totalSeconds = h.n * 2;
                         v.revision = ++h.n;
                         return HistoryStep::Record;
                       },
                       &history};
  source.owner = 7;
  ASSERT_TRUE(model.beginHistory(source));
  unsigned windows = 0;
  while (model.historyBusy()) {
    ASSERT_TRUE(model.historyTick());
    EXPECT_LE(model.lastHistoryWork(), 256);
    ++windows;
    if (model.historyBusy()) EXPECT_FALSE(model.changed(subscription));
  }
  EXPECT_EQ(windows, 197u);  // 196 bounded data windows and a terminal empty cursor.
  EXPECT_TRUE(model.changed(subscription));
  EXPECT_EQ(model.window().provenance.capture, 50000u);
  EXPECT_EQ(model.window().rows[0].page, 40000u);
  EXPECT_EQ(model.window().rows[0].seconds, 80000u);
  EXPECT_TRUE(model.window().rows[0].readingKnown);
}
}  // namespace
namespace {
TEST_F(IndexTest, FreshWriterRecoversBeforeChoosingInactiveSlot) {
  publish(2);
  Index fresh{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(fresh.begin({2, 1, 7, 11}));
  row(9);
  ASSERT_TRUE(fresh.append(record));
  Index warm{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(warm.recover());
  EXPECT_EQ(warm.count(), 2u);
  EXPECT_EQ(warm.provenance().generation, 1u);
  ASSERT_TRUE(warm.read({warm.provenance(), 0}, record));
  EXPECT_STREQ(record.path.data(), "/books/00000.epub");
}
TEST_F(IndexTest, AccountInvalidationErasesRowsAndOldLifetimeStaysRetired) {
  publish(2);
  ReadModel old{index};
  ASSERT_TRUE(old.materialize({0, 2, 16384}));
  auto subscription = old.subscribe();
  BookRow current;
  current.title[0] = 'A';
  PersonalCard resolved;
  resolved.progress = {0, true};
  resolved.timeLeft = {3600, true};
  old.setContinue(current, true, &resolved);
  EXPECT_TRUE(old.window().resume.timeLeftKnown);
  old.invalidate(Invalidation::Account);
  EXPECT_FALSE(old.window().resume.supplied);
  EXPECT_FALSE(old.window().resume.progressKnown);
  EXPECT_FALSE(old.window().resume.timeLeftKnown);
  EXPECT_EQ(old.window().resume.timeLeftAmount, 0u);
  EXPECT_EQ(old.window().count, 0);
  EXPECT_EQ(old.window().rows[0].title[0], 0);
  ReadModel next{index};
  ASSERT_TRUE(next.materialize({0, 2, 16384}));
  EXPECT_FALSE(next.changed(subscription));
}
TEST_F(IndexTest, SourceErrorCannotPublishPartialOrEmptySuccess) {
  publish(2);
  ReadModel model{index};
  DeviceIndex worker{index, model};
  IndexSource source{[](void*, IndexRecord&) { return ScanStep::Error; }, nullptr};
  ASSERT_TRUE(worker.start(source, {2, 1, 7, 11}));
  EXPECT_FALSE(worker.tick());
  EXPECT_FALSE(worker.busy());
  EXPECT_EQ(index.provenance().generation, 1u);
  EXPECT_EQ(index.count(), 2u);
}
}  // namespace
namespace {
TEST_F(IndexTest, SamePathCannotOverlayDifferentEdition) {
  publish(1);
  ReadModel model{index};
  ASSERT_TRUE(model.materialize({0, 1, 16384}));
  struct Input {
    unsigned n = 0;
  } state;
  HistorySource source{[](void* p, ReadingVisit& visit) {
                         auto& input = *static_cast<Input*>(p);
                         if (input.n++) return HistoryStep::End;
                         visit.path = "/books/00000.epub";
                         visit.sample.totalSeconds = 123;
                         visit.source.book.bytes[0] = 1;
                         visit.source.edition.bytes[0] = 9;
                         visit.source.revision.bytes[0] = 3;
                         visit.revision = 1;
                         return HistoryStep::Record;
                       },
                       &state};
  source.owner = 7;
  ASSERT_TRUE(model.beginHistory(source));
  while (model.historyBusy()) ASSERT_TRUE(model.historyTick());
  EXPECT_FALSE(model.window().rows[0].readingKnown);
}
}  // namespace
namespace {
TEST_F(IndexTest, LayoutEditorIsAdmittedOnlyByAnExplicitEditAndReusedAfterRetry) {
  struct Cleanup {
    ~Cleanup() {
      denyLayoutOwner = false;
      leaveLocalLibrary();
      bindSettingsAuthorization(nullptr);
    }
  } cleanup;
  layoutOwnerAllocations = 0;
  bindSettingsAuthorization([] { return true; });
  enterLocalLibrary();
  workLocalLibrary();
  auto& library = offlineLibrary();
  ASSERT_TRUE(library.requestHomePage(0));
  workLocalLibrary();
  EXPECT_EQ(layoutOwnerAllocations, 0u);
  LayoutEdit edit;
  edit.kind = LayoutEditKind::Reset;
  edit.revision = library.homePage().revision;
  denyLayoutOwner = true;
  const auto bytes = card.files;
  EXPECT_EQ(library.editLayout(edit), CommandStatus::Unavailable);
  denyLayoutOwner = false;
  EXPECT_EQ(card.files, bytes);
  EXPECT_NE(library.layoutEditResult().status, LayoutEditStatus::Pending);
  ASSERT_EQ(library.editLayout(edit), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(library.layoutEditResult().status, LayoutEditStatus::Saved);
  const auto allocations = layoutOwnerAllocations;
  edit.revision = library.homePage().revision;
  ASSERT_EQ(library.editLayout(edit), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(library.layoutEditResult().status, LayoutEditStatus::Saved);
  EXPECT_EQ(layoutOwnerAllocations, allocations);
}
TEST_F(IndexTest, DirectoryWalkerIsColdScanStorageAndAdmissionFailureKeepsSavedIndex) {
  struct Cleanup {
    ~Cleanup() {
      denyScanOwner = false;
      leaveLocalLibrary();
    }
  } cleanup;
  leaveLocalLibrary();
  publishAccountView({});
  card.files["/"] = "";  // The minimal HAL fixture exposes an empty scan root.
  scanOwnerAllocations = 0;
  enterLocalLibrary();
  EXPECT_EQ(scanOwnerAllocations, 1u);
  for (unsigned tick = 0; tick < 16; ++tick) workLocalLibrary();
  auto& library = offlineLibrary();
  const auto saved = library.snapshot().generation;
  ASSERT_EQ(saved, 1u);
  EXPECT_EQ(scanOwnerAllocations, 1u);
  EXPECT_EQ(card.handles, 0);
  denyScanOwner = true;
  ASSERT_EQ(library.submit(Intent::Refresh), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(scanOwnerAllocations, 2u);  // Completion retired the first owner.
  EXPECT_EQ(library.snapshot().generation, saved);
  EXPECT_EQ(card.handles, 0);
  denyScanOwner = false;
  ASSERT_EQ(library.submit(Intent::Refresh), CommandStatus::Accepted);
  for (unsigned tick = 0; tick < 16; ++tick) workLocalLibrary();
  EXPECT_EQ(scanOwnerAllocations, 3u);
  EXPECT_EQ(library.snapshot().generation, saved + 1);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(IndexTest, SavedLibraryEntryAndNetworkRestoreNeedNoDirectoryWalker) {
  struct Cleanup {
    ~Cleanup() { leaveLocalLibrary(); }
  } cleanup;
  leaveLocalLibrary();
  publishAccountView({});
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  scanOwnerAllocations = 0;
  enterLocalLibrary();
  EXPECT_EQ(scanOwnerAllocations, 0u);
  parkLocalLibrary();
  restoreLocalLibrary();
  EXPECT_EQ(scanOwnerAllocations, 0u);
  EXPECT_EQ(offlineLibrary().snapshot().generation, 1u);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(IndexTest, RealLibraryPaintIsIoFreeAndOpenResolvesInWorker) {
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  card.files[record.path.data()] = "synthetic book";
  enterLocalLibrary();
  auto& library = offlineLibrary();
  workLocalLibrary();
  EXPECT_EQ(library.window().windowCount, 0);
  EXPECT_EQ(library.window().publication, 0u);
  ASSERT_TRUE(library.requestWindow({0, 1, 16384}));
  workLocalLibrary();
  const auto window = library.window();
  ASSERT_EQ(window.count, 1);
  card.events.clear();
  for (unsigned paint = 0; paint < 100; ++paint) {
    EXPECT_EQ(library.window().count, 1);
    EXPECT_EQ(library.snapshot().generation, 1u);
  }
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(library.open(window.rows[0].key), CommandStatus::Accepted);
  EXPECT_TRUE(card.events.empty());
  std::string path;
  EXPECT_FALSE(takeIndexedOpenRequest(path));
  workLocalLibrary();
  EXPECT_TRUE(takeIndexedOpenRequest(path));
  EXPECT_EQ(path, "/books/00000.epub");
  EXPECT_FALSE(takeIndexedOpenRequest(path));
  leaveLocalLibrary();
  EXPECT_EQ(library.window().availability, Availability::NotSaved);
}
}  // namespace
namespace {
TEST_F(IndexTest, CrossAccountHistoryRejectedBeforeProviderRead) {
  publish(1);
  ReadModel model{index};
  ASSERT_TRUE(model.materialize({0, 1, 16384}));
  unsigned calls = 0;
  HistorySource source{[](void* p, ReadingVisit&) {
                         ++*static_cast<unsigned*>(p);
                         return HistoryStep::End;
                       },
                       &calls, 8, 1};
  card.events.clear();
  EXPECT_FALSE(model.beginHistory(source));
  EXPECT_EQ(calls, 0u);
  EXPECT_TRUE(card.events.empty());
}
TEST_F(IndexTest, HistoryScratchIsColdReusableAndAllocationFailureKeepsPublishedWindow) {
  publish(1);
  const auto before = ownerAllocations;
  ReadModel model{index};
  EXPECT_EQ(ownerAllocations, before);
  ASSERT_TRUE(model.materialize({0, 1, 16384}));
  const auto saved = model.window();
  HistorySource source{[](void*, ReadingVisit&) { return HistoryStep::End; }, nullptr, 7, 1};
  denyNextOwner = true;
  EXPECT_FALSE(model.beginHistory(source));
  EXPECT_FALSE(model.historyBusy());
  EXPECT_EQ(model.window().publication, saved.publication);
  EXPECT_EQ(model.window().rows[0].key, saved.rows[0].key);
  ASSERT_TRUE(model.beginHistory(source));
  ASSERT_TRUE(model.historyTick());
  const auto allocated = ownerAllocations;
  ASSERT_TRUE(model.beginHistory(source));
  ASSERT_TRUE(model.historyTick());
  EXPECT_EQ(ownerAllocations, allocated);
}
TEST_F(IndexTest, ScanRecordIsColdAndFailureCannotStartAnIndexGeneration) {
  publish(1);
  ReadModel model{index};
  const auto before = ownerAllocations;
  DeviceIndex worker{index, model};
  EXPECT_EQ(ownerAllocations, before);
  static_assert(sizeof(DeviceIndex) <= 128);
  IndexSource source{[](void*, IndexRecord&) { return ScanStep::End; }};
  denyNextOwner = true;
  EXPECT_FALSE(worker.start(source, {2, 1, 7, 11}));
  EXPECT_FALSE(worker.busy());
  EXPECT_EQ(index.provenance().generation, 1u);
  ASSERT_TRUE(worker.start(source, {2, 1, 7, 11}));
  ASSERT_TRUE(worker.tick());
  EXPECT_FALSE(worker.busy());
  EXPECT_EQ(index.provenance().generation, 2u);
}
}  // namespace
namespace {
TEST_F(IndexTest, BatchedWindowsShareOneRowByteBudgetAndGeneration) {
  publish(10000);
  ReadModel model{index};
  WindowBatchRequest batch;
  batch.count = 3;
  batch.windows[0] = {0, 1, 16384};
  batch.windows[1] = {100, 11, 16384};
  batch.windows[2] = {9980, 12, 16384};
  ASSERT_TRUE(model.materializeBatch(batch));
  auto value = model.window();
  EXPECT_EQ(value.windowCount, 3);
  EXPECT_EQ(value.count, 24);
  EXPECT_EQ(value.windows[1].first, 1);
  EXPECT_EQ(value.windows[2].first, 12);
  EXPECT_STREQ(value.rows[1].title.data(), "Synthetic 00100");
  EXPECT_STREQ(value.rows[12].title.data(), "Synthetic 09980");
  EXPECT_LE(value.bytes, 16384u);
  card.events.clear();
  batch.windows[2].limit = 13;
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_TRUE(card.events.empty());
  batch.windows[2].limit = 12;
  batch.windows[1].bytes = 1;
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_TRUE(card.events.empty());
  batch.count = 17;
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_TRUE(card.events.empty());
}
TEST_F(IndexTest, BatchErrorIsConfinedToItsWindow) {
  publish(3);
  card.files["/data-a"][100] ^= 1;
  ReadModel model{index};
  WindowBatchRequest batch;
  batch.count = 2;
  batch.windows[0] = {0, 1, 16384};
  batch.windows[1] = {1, 1, 16384};
  EXPECT_FALSE(model.materializeBatch(batch));
  const auto value = model.window();
  EXPECT_EQ(value.windows[0].availability, Availability::Unavailable);
  EXPECT_EQ(value.windows[1].availability, Availability::Ready);
  EXPECT_EQ(value.count, 1);
  EXPECT_STREQ(value.rows[0].title.data(), "Synthetic 00001");
}
}  // namespace
namespace {
TEST_F(IndexTest, ReusedSameLengthSlotCannotMasqueradeAsBackupGeneration) {
  publish(2);
  publish(2, 2);
  ASSERT_TRUE(index.begin({3, 1, 7, 11}));
  row(9);
  ASSERT_TRUE(index.append(record));
  ASSERT_TRUE(index.append(record));
  index.cancel();  // Complete length, unpublished replacement of the old backup slot.
  card.files["/index"][0] = 'x';
  Index restarted{Paths, "/data-a", "/data-b"};
  EXPECT_FALSE(restarted.recover());
  EXPECT_FALSE(restarted.ready());  // Never label generation-three data as generation one.
}
TEST_F(IndexTest, DamagedCurrentReselectsBackupBeforeReusingSlot) {
  publish(2);
  publish(3, 2);
  card.files["/data-b"].resize(1);
  ASSERT_TRUE(index.begin({3, 1, 7, 11}));
  row(9);
  ASSERT_TRUE(index.append(record));
  index.cancel();
  Index restarted{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(restarted.recover());
  EXPECT_EQ(restarted.provenance().generation, 1u);
  EXPECT_EQ(restarted.count(), 2u);
}
}  // namespace
namespace {
TEST_F(IndexTest, UncertainFinalBarrierReconcilesVisibleGenerationBeforeRetry) {
  publish(1);
  const auto seed = card;
  ASSERT_TRUE(index.begin({2, 1, 7, 12}));
  row(9);
  ASSERT_TRUE(index.append(record));
  card.events.clear();
  ASSERT_TRUE(index.commit());
  int last = -1;
  for (size_t i = 0; i < card.events.size(); ++i)
    if (card.events[i] == "fs-sync:before") last = static_cast<int>(i);
  ASSERT_GE(last, 0);
  card = seed;
  Index retry{Paths, "/data-a", "/data-b"};
  ASSERT_TRUE(retry.begin({2, 1, 7, 12}));
  row(9);
  ASSERT_TRUE(retry.append(record));
  card.events.clear();
  card.fail = last;
  EXPECT_FALSE(retry.commit());
  EXPECT_EQ(retry.provenance().generation, 2u);
  EXPECT_TRUE(retry.ready());
  card.fail = -1;
  EXPECT_TRUE(retry.begin({3, 1, 7, 12}));
  retry.cancel();
}

struct SavedSelection {
  BookListMeta meta{{9, 4, 17, 7}, 37, 15, 0, 2, 2026, PersonalState::Ready, true, false, true, true};
  uint32_t reads = 0;
  bool change = false, bad = false;
  static BookListMeta peek(void* ctx, WindowSource) {
    auto& f = *static_cast<SavedSelection*>(ctx);
    auto m = f.meta;
    if (f.change && f.reads) m.provenance.capture++;
    return m;
  }
  static bool read(void* ctx, WindowSource, uint32_t rank, BookRow& book) {
    auto& f = *static_cast<SavedSelection*>(ctx);
    ++f.reads;
    book = {};
    book.key = {f.meta.provenance, rank};
    book.title[0] = 'S';
    if (f.bad) book.title.fill('x');
    return true;
  }
  BookListSource source() { return {this, peek, read}; }
};
TEST_F(IndexTest, RegisteredBookListSharesOneSnapshotWithNativeAndPagesItsOwnMembership) {
  publish(2);
  ReadModel model{index};
  BookListProjection scratch;
  SavedSelection saved;
  model.setBookListScratch(&scratch);
  model.setBookListSource(saved.source(), {17, 4}, 2026);
  WindowBatchRequest batch;
  batch.count = 2;
  batch.windows[0] = {0, 4, LibraryBytes, WindowSource::Recent, WindowPresentation::Preview};
  batch.windows[1] = {0, 3, LibraryBytes, WindowSource::OnDevice, WindowPresentation::Preview};
  ASSERT_TRUE(model.materializeBatch(batch));
  const auto preview = model.window();
  EXPECT_EQ(preview.windows[0].total, 37u);
  EXPECT_EQ(preview.windows[0].count, 4);
  EXPECT_TRUE(preview.windows[0].ageKnown);
  EXPECT_EQ(preview.windows[0].ageDays, 2u);
  EXPECT_EQ(preview.windows[1].total, 2u);
  EXPECT_EQ(preview.rows[4].key.provenance, index.provenance());
  EXPECT_EQ(preview.fileAvailability[0], FileAvailability::Unknown);
  EXPECT_EQ(preview.fileAvailability[4], FileAvailability::OnCard);
  ASSERT_TRUE(model.materialize({12, 12, LibraryBytes, WindowSource::Recent}));
  const auto full = model.window();
  EXPECT_EQ(full.count, 3);
  EXPECT_EQ(full.total, 37u);
  EXPECT_EQ(full.provenance, saved.meta.provenance);
  EXPECT_EQ(full.windows[0].total, 37u);
  EXPECT_EQ(full.rows[0].key.ordinal, 12u);
  model.invalidate(Invalidation::Account);
  ASSERT_TRUE(model.materialize({0, 4, LibraryBytes, WindowSource::Recent, WindowPresentation::Preview}));
  EXPECT_EQ(model.window().windows[0].availability, Availability::NotSaved);
}
TEST_F(IndexTest, PublishedBookListYearSurvivesTheWindowAndRetiresWithItsSource) {
  publish(2);
  ReadModel model{index};
  BookListProjection scratch;
  SavedSelection saved;
  model.setBookListScratch(&scratch);
  model.setBookListSource(saved.source(), {17, 4}, 2026);
  ASSERT_TRUE(model.materialize({0, 4, LibraryBytes, WindowSource::FinishedYear, WindowPresentation::Preview}));
  EXPECT_EQ(model.window().windows[0].year, 2026);
  model.invalidate(Invalidation::Account);
  ASSERT_TRUE(model.materialize({0, 4, LibraryBytes, WindowSource::FinishedYear, WindowPresentation::Preview}));
  EXPECT_EQ(model.window().windows[0].year, 0);
}
TEST_F(IndexTest, ChangedOrMalformedSourceClearsItsPageWithoutSuppressingNativeSibling) {
  publish(2);
  ReadModel model{index};
  SavedSelection saved;
  model.setBookListSource(saved.source(), {17, 4}, 2026);
  saved.change = true;
  ASSERT_TRUE(model.materialize({0, 12, LibraryBytes, WindowSource::Recent}));
  EXPECT_EQ(model.window().count, 0);
  EXPECT_EQ(model.window().windows[0].total, 0u);
  saved.change = false;
  saved.bad = true;
  WindowBatchRequest batch;
  batch.count = 2;
  batch.windows[0] = {0, 12, LibraryBytes, WindowSource::Recent};
  batch.windows[1] = {0, 2, LibraryBytes, WindowSource::OnDevice};
  EXPECT_FALSE(model.materializeBatch(batch));
  const auto snapshot = model.window();
  EXPECT_EQ(snapshot.windows[0].count, 0);
  EXPECT_EQ(snapshot.windows[1].count, 2);
  EXPECT_EQ(snapshot.rows[0].key.provenance, index.provenance());
}
}  // namespace

TEST_F(IndexTest, WidgetBatchPreservesIndependentContinueMissingShelfAndLocalFailure) {
  publish(2);
  ReadModel model{index};
  BookRow recent;
  recent.title[0] = 'R';
  recent.readingKnown = true;
  recent.page = 42;
  recent.pages = 100;
  model.setContinue(recent, true);
  WindowBatchRequest batch;
  batch.count = 3;
  batch.windows[0] = {0, 1, 16384, WindowSource::Continue};
  batch.windows[1] = {0, 3, 16384, WindowSource::Recent};
  batch.windows[2] = {0, 1, 16384, WindowSource::OnDevice};
  ASSERT_TRUE(model.materializeBatch(batch));
  auto value = model.window();
  EXPECT_EQ(value.windows[0].availability, Availability::Ready);
  EXPECT_EQ(value.windows[0].count, 1);
  EXPECT_EQ(value.windows[1].availability, Availability::NotSaved);
  EXPECT_EQ(value.windows[1].count, 0);
  EXPECT_EQ(value.windows[2].total, 2);
  ASSERT_TRUE(model.beginHistory({[](void*, ReadingVisit&) { return HistoryStep::End; }, nullptr, 7, 1}));
  ASSERT_TRUE(model.historyTick());
  EXPECT_TRUE(model.window().rows[0].readingKnown);
  EXPECT_EQ(model.window().rows[0].page, 42u);
  card.files["/data-a"][100] ^= 1;
  EXPECT_FALSE(model.materializeBatch(batch));
  value = model.window();
  EXPECT_EQ(value.windows[0].availability, Availability::Ready);
  EXPECT_EQ(value.windows[0].count, 1);
  EXPECT_EQ(value.windows[1].availability, Availability::NotSaved);
  EXPECT_EQ(value.windows[2].availability, Availability::Unavailable);
  ASSERT_TRUE(model.beginHistory({[](void*, ReadingVisit&) { return HistoryStep::End; }, nullptr, 7, 1}));
  ASSERT_TRUE(model.historyTick());
  EXPECT_TRUE(model.window().rows[0].readingKnown);
  EXPECT_EQ(model.window().rows[0].page, 42);
}

TEST(LibraryUpgradeNotice, CachedReadsNeverCheckpointAndDismissalRunsOnlyOnWorker) {
  using namespace booksync;
  static unsigned writes;
  writes = 0;
  auto dismiss = []() {
    ++writes;
    publishUpgradeState(false, false, nullptr);
    return true;
  };
  publishUpgradeState(true, false, dismiss);
  for (unsigned paint = 0; paint < 5; ++paint) EXPECT_TRUE(offlineLibrary().snapshot().upgradeNoticePending);
  EXPECT_EQ(writes, 0u);
  EXPECT_EQ(offlineLibrary().submit(Intent::DismissUpgradeNotice), CommandStatus::Accepted);
  EXPECT_EQ(writes, 0u);
  workLocalLibrary();
  EXPECT_EQ(writes, 1u);
  EXPECT_FALSE(offlineLibrary().snapshot().upgradeNoticePending);
  workLocalLibrary();
  EXPECT_EQ(writes, 1u);
  publishUpgradeState(false, false, nullptr);
}

TEST_F(IndexTest, QuerySnapshotUsesLibrarySubscriptionAndDoesNoPaintIo) {
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  enterLocalLibrary();
  auto& library = offlineLibrary();
  workLocalLibrary();
  const auto subscription = library.subscribe();
  QueryRequest request{};
  request.filter.where = QueryWhere::OnDevice;
  ASSERT_TRUE(library.requestQuery(request));
  workLocalLibrary();
  QueryResult result{};
  library.readQuery(result);
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.count, 1);
  EXPECT_TRUE(library.changed(subscription));
  card.events.clear();
  for (unsigned paint = 0; paint < 100; ++paint) library.readQuery(result);
  EXPECT_TRUE(card.events.empty());
  invalidateLocalCapture();
  library.readQuery(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  leaveLocalLibrary();
  library.readQuery(result);
  EXPECT_EQ(result.availability, Availability::NotSaved);
}

TEST(ReadModel, StatsBatchChargesItsFixedPayloadAndRejectsUnknownKinds) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.rows = 1;
  batch.windows[0].limit = 1;
  const uint32_t metadata = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
  batch.bytes = metadata + sizeof(BookRow);
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(StatsWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.statsWidgets = 1u << StatsWidgetCount;
  EXPECT_FALSE(ReadModel::accepts(batch));
}
TEST_F(IndexTest, PersonalBudgetCountsFourDiscoverRowsAndRejectsBeforeStorage) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 1, LibraryBytes, WindowSource::OnDevice};
  batch.personalWidgets = 8;
  batch.rows = 5;
  constexpr uint32_t metadata = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
  batch.bytes = metadata + sizeof(BookRow) + personalWidgetBytes(8);
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.rows = 4;
  card.events.clear();
  ReadModel model(index);
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_TRUE(card.events.empty());
  batch.rows = 5;
  --batch.bytes;
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_TRUE(card.events.empty());
  batch.bytes = LibraryBytes;
  batch.personalWidgets = 16;
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.personalWidgets = 8;
  batch.personalPick = 1000000001;
  EXPECT_FALSE(ReadModel::accepts(batch));
}
TEST_F(IndexTest, NewPersonalRequestsStayOffOnX3) {
  leaveLocalLibrary();
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 1, LibraryBytes, WindowSource::OnDevice};
  batch.personalWidgets = 1;
  EXPECT_FALSE(offlineLibrary().requestBatch(batch));
  leaveLocalLibrary();
}

TEST(ReadModel, CombinedStatsAndPersonalChargeBothConcretePayloads) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.rows = 2;
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  batch.personalWidgets = 1;
  constexpr uint32_t metadata = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
  batch.bytes = metadata + sizeof(BookRow) + sizeof(StatsWidgetBatch) + personalWidgetBytes(1);
  EXPECT_TRUE(ReadModel::accepts(batch));
  --batch.bytes;
  EXPECT_FALSE(ReadModel::accepts(batch));
  ++batch.bytes;
  batch.rows = 1;
  EXPECT_FALSE(ReadModel::accepts(batch));
}

TEST(ReadModel, TimeChargesItsPayloadAlongsidePersonalAndStats) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.rows = 3;
  batch.windows[0].limit = 1;
  batch.personalWidgets = personalWidgetBit(PersonalWidget::Highlight);
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  batch.timeWidgets = timeWidgetBit(TimeWidget::Clock);
  batch.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow) +
                personalWidgetBytes(batch.personalWidgets) + sizeof(StatsWidgetBatch);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(TimeWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
}

TEST(ContinueBudget, SummaryAndContextAreChargedToCaller) {
  booksync::WindowBatchRequest request;
  request.count = 1;
  auto& window = request.windows[0];
  window.source = booksync::WindowSource::Continue;
  window.limit = 1;
  window.bytes = sizeof(booksync::WindowSpan) + sizeof(booksync::BookRow);
  EXPECT_FALSE(booksync::ReadModel::accepts(request));
  window.bytes += sizeof(booksync::ContinueValues);
  EXPECT_TRUE(booksync::ReadModel::accepts(request));
}

TEST_F(IndexTest, CompactNativeBookListUsesBoundedProjectionAndFullListRemainsUnchanged) {
  publish(100);
  ReadModel model{index};
  booksync::BookListProjection scratch;
  model.setBookListScratch(&scratch);
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 3, booksync::LibraryBytes, WindowSource::OnDevice, booksync::WindowPresentation::Preview};
  ASSERT_TRUE(model.materializeBatch(batch));
  auto result = model.window();
  EXPECT_EQ(result.windows[0].count, 3);
  EXPECT_EQ(result.windows[0].total, 100);
  EXPECT_EQ(scratch.count, 3);
  batch.windows[0] = {0, 12, booksync::LibraryBytes, WindowSource::OnDevice};
  model.setBookListScratch(nullptr);
  ASSERT_TRUE(model.materializeBatch(batch));
  EXPECT_EQ(model.window().count, 12);
}
TEST_F(IndexTest, FailedPreviewWorkspaceLeavesContinueSiblingUsable) {
  publish(4);
  ReadModel model{index};
  BookRow recent;
  recent.title[0] = 'A';
  model.setContinue(recent, true);
  WindowBatchRequest batch;
  batch.count = 2;
  batch.windows[0] = {0, 1, booksync::LibraryBytes, WindowSource::Continue};
  batch.windows[1] = {0, 3, booksync::LibraryBytes, WindowSource::OnDevice, booksync::WindowPresentation::Preview};
  EXPECT_FALSE(model.materializeBatch(batch));
  const auto result = model.window();
  EXPECT_EQ(result.windows[0].availability, Availability::Ready);
  EXPECT_EQ(result.windows[0].count, 1);
  EXPECT_EQ(result.windows[1].availability, Availability::Unavailable);
  EXPECT_EQ(result.windows[1].count, 0);
}

#include "booksync/services/Clock.h"
#include "booksync/services/DeviceBridge.h"
#include "booksync/services/Layout.h"
TEST(ReadModel, BatteryAndStatsShareTheFixedByteBudget) {
  WindowBatchRequest request;
  request.count = 1;
  request.rows = 1;
  request.windows[0].limit = 1;
  request.battery = true;
  request.statsWidgets = statsWidgetBit(StatsWidget::Week);
  const uint32_t bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow) +
                         sizeof(StatsWidgetBatch) + sizeof(BatteryWidgetValue);
  request.bytes = bytes - 1;
  EXPECT_FALSE(ReadModel::accepts(request));
  request.bytes = bytes;
  EXPECT_TRUE(ReadModel::accepts(request));
}
TEST_F(IndexTest, X3RejectsRawBatteryBatchesWithoutSourceReads) {
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  ASSERT_TRUE(runtime.commit());
  enterLocalLibrary();
  workLocalLibrary();
  auto& library = offlineLibrary();
  EXPECT_TRUE(library.homePage().textOnly);
  WindowBatchRequest request;
  request.count = 1;
  request.windows[0] = {0, 1, LibraryBytes, WindowSource::Unknown};
  request.battery = true;
  card.events.clear();
  EXPECT_FALSE(library.requestBatch(request));
  BatteryWidgetValue out;
  library.readBatteryWidget(out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  EXPECT_TRUE(card.events.empty());
  leaveLocalLibrary();
}
#include "booksync/interface/Achievements.h"
TEST(ReadModel, AccountAwardsChargeTheirOwnPayloadAlongsideStatistics) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.rows = 1;
  batch.achievements = true;
  constexpr auto metadata = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
  batch.bytes = metadata + sizeof(BookRow) + sizeof(AchievementWidget) - 1;
  EXPECT_FALSE(ReadModel::accepts(batch));
  ++batch.bytes;
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(StatsWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
}
TEST(ReadModel, LocalEligibilityChargesItsOwnBytesAlongsideEveryOtherPayload) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.rows = 3;
  batch.personalWidgets = personalWidgetBit(PersonalWidget::Highlight);
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  batch.timeWidgets = timeWidgetBit(TimeWidget::Clock);
  batch.dust = true;
  batch.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow) +
                personalWidgetBytes(batch.personalWidgets) + sizeof(StatsWidgetBatch) + sizeof(TimeWidgetBatch);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(DustWidget);
  EXPECT_TRUE(ReadModel::accepts(batch));
  --batch.bytes;
  EXPECT_FALSE(ReadModel::accepts(batch));
}
TEST_F(IndexTest, LocalEligibilityRequestIsRejectedOnX3BeforeAnyStorageWork) {
  leaveLocalLibrary();
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.dust = true;
  const auto events = card.events.size();
  EXPECT_FALSE(offlineLibrary().requestBatch(batch));
  EXPECT_EQ(card.events.size(), events);
  leaveLocalLibrary();
}
TEST(ReadModel, WordChargesItsFixedPayloadAlongsideStats) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.rows = 1;
  batch.windows[0].limit = 1;
  batch.word = true;
  batch.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(WordWidget);
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.statsWidgets = statsWidgetBit(StatsWidget::Today);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(StatsWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
}
TEST(WordLibrary, MissingAndRetiredPublicationHasNoPaintIOOrLookupAuthority) {
  card = {};
  enterLocalLibrary();
  auto& library = offlineLibrary();
  WordWidget out;
  card.events.clear();
  for (unsigned i = 0; i < 50; ++i) {
    library.readWordWidget(out);
    EXPECT_EQ(out.state, StatsCardState::NotSaved);
    EXPECT_EQ(library.lookupWord(7), CommandStatus::Unavailable);
  }
  EXPECT_TRUE(card.events.empty());
  leaveLocalLibrary();
  card.events.clear();
  library.readWordWidget(out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  EXPECT_TRUE(card.events.empty());
}

TEST(WordLibrary, X3RefusesNewWidgetRequests) {
  card = {};
  enterLocalLibrary();
  workLocalLibrary();
  auto& library = offlineLibrary();
  ASSERT_TRUE(library.homePage().textOnly);
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.word = true;
  EXPECT_FALSE(library.requestBatch(batch));
  leaveLocalLibrary();
}
TEST(ReadModel, BuddyChargesItsFixedPayloadAlongsideTheStatsBatch) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.rows = 1;
  batch.windows[0].limit = 1;
  batch.buddy = true;
  batch.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(BuddyWidget);
  EXPECT_TRUE(ReadModel::accepts(batch));
  batch.statsWidgets = statsWidgetBit(StatsWidget::Today);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(StatsWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
}
TEST(ReadModel, ChapterSummaryChargesItsOwnFixedPayloadAlongsideStatistics) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.rows = 1;
  batch.nextStop = true;
  constexpr uint32_t metadata = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
  batch.bytes = metadata + sizeof(BookRow) + sizeof(NextStopWidget);
  EXPECT_TRUE(ReadModel::accepts(batch));
  --batch.bytes;
  EXPECT_FALSE(ReadModel::accepts(batch));
  ++batch.bytes;
  batch.statsWidgets = statsWidgetBit(StatsWidget::Week);
  EXPECT_FALSE(ReadModel::accepts(batch));
  batch.bytes += sizeof(StatsWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
}
TEST_F(IndexTest, PersonalWidgetBatchKeepsOversizeSiblingAndOwnerRetirementIndependent) {
  publish(2);
  ReadModel model{index};
  PersonalWidgetValues discover, recommended;
  discover.state = recommended.state = PersonalWidgetState::Ready;
  discover.total = discover.count = discover.rows = 4;
  recommended.total = recommended.count = recommended.rows = 1;
  for (uint8_t i = 0; i < 4; ++i) {
    discover.books[i].key = {{8, 4, 17, 0}, i};
    discover.books[i].title[0] = 'D';
  }
  recommended.books[0] = discover.books[0];
  model.setPersonalWidgetSources(&discover, &recommended, {17, 4});
  WindowBatchRequest batch;
  batch.count = 2;
  batch.windows[0] = {0, 4, LibraryBytes, WindowSource::Random, WindowPresentation::Preview};
  batch.windows[1] = {0, 1, LibraryBytes, WindowSource::Recommended, WindowPresentation::Preview};
  ASSERT_TRUE(model.materializeBatch(batch));
  ASSERT_EQ(model.window().count, 5);
  discover.bytes = LibraryBytes + 1;
  EXPECT_FALSE(model.materializeBatch(batch));
  EXPECT_EQ(model.window().windows[0].availability, Availability::Unavailable);
  EXPECT_EQ(model.window().windows[0].count, 0);
  EXPECT_EQ(model.window().windows[1].availability, Availability::Ready);
  EXPECT_EQ(model.window().windows[1].count, 1);
  model.invalidate(Invalidation::Account);
  ASSERT_TRUE(model.materializeBatch(batch));
  EXPECT_EQ(model.window().count, 0);
  EXPECT_EQ(model.window().windows[1].availability, Availability::NotSaved);
}
TEST_F(IndexTest, DiscoverAllUsesItsFrozenSourceAndNeverNativeOrAnotherPresetMembership) {
  publish(2);
  ReadModel model{index};
  SavedSelection saved;
  model.setBookListSource(saved.source(), {17, 4}, 2026);
  ASSERT_TRUE(model.materialize({0, 5, LibraryBytes, WindowSource::Random}));
  EXPECT_EQ(model.window().windows[0].availability, Availability::NotSaved);
  model.setPersonalWidgetSources(nullptr, nullptr, {17, 4}, saved.source());
  ASSERT_TRUE(model.materialize({12, 5, LibraryBytes, WindowSource::Random}));
  EXPECT_EQ(model.window().count, 3);
  EXPECT_EQ(model.window().total, 37u);
  EXPECT_EQ(model.window().provenance, saved.meta.provenance);
  EXPECT_EQ(model.window().rows[0].key.ordinal, 12u);
  model.invalidate(Invalidation::Account);
  ASSERT_TRUE(model.materialize({0, 5, LibraryBytes, WindowSource::Random}));
  EXPECT_EQ(model.window().count, 0);
  EXPECT_EQ(model.window().windows[0].availability, Availability::NotSaved);
}
TEST_F(IndexTest, PersonalWidgetRejectsForeignAndDuplicatePreparedRows) {
  publish(2);
  ReadModel model{index};
  PersonalWidgetValues value;
  value.state = PersonalWidgetState::Ready;
  value.count = value.rows = value.total = 4;
  for (uint8_t i = 0; i < 4; ++i) {
    value.books[i].key = {{8, 4, 17, 0}, i};
    value.books[i].title[0] = 'D';
  }
  model.setPersonalWidgetSources(&value, nullptr, {17, 4});
  value.books[3].key = value.books[0].key;
  EXPECT_FALSE(model.materialize({0, 4, LibraryBytes, WindowSource::Random, WindowPresentation::Preview}));
  EXPECT_EQ(model.window().count, 0);
  value.books[3].key.ordinal = 3;
  value.books[3].key.provenance.accountEpoch = 3;
  EXPECT_FALSE(model.materialize({0, 4, LibraryBytes, WindowSource::Random, WindowPresentation::Preview}));
  EXPECT_EQ(model.window().count, 0);
}

TEST_F(IndexTest, SavedListMembershipCannotQueryAnUnrelatedIndexAccount) {
  publish(2);
  ReadModel model{index};
  struct Capture {
    ListsWidgetMeta meta;
    bool resolved = false;
  } capture;
  capture.meta.state = PersonalState::Ready;
  capture.meta.provenance = index.provenance();
  ListsWidgetSource source{&capture, [](void* context) { return static_cast<Capture*>(context)->meta; }, nullptr,
                           [](void* context, ListKey, std::array<char, 64>& scope) {
                             static_cast<Capture*>(context)->resolved = true;
                             std::snprintf(scope.data(), scope.size(), "saved-scope");
                             return true;
                           }};
  model.setListsWidgetSource(source, {capture.meta.provenance.owner, capture.meta.provenance.accountEpoch});
  std::array<char, 64> scope{};
  ASSERT_TRUE(model.savedListScope({capture.meta.provenance, 0}, scope));
  EXPECT_TRUE(capture.resolved);
  ++capture.meta.provenance.owner;
  capture.resolved = false;
  model.setListsWidgetSource(source, {capture.meta.provenance.owner, capture.meta.provenance.accountEpoch});
  EXPECT_FALSE(model.savedListScope({capture.meta.provenance, 0}, scope));
  EXPECT_FALSE(capture.resolved);
  EXPECT_FALSE(scope[0]);
}

TEST(ReadModel, IntegratedDeviceSyncAndBatteryChargeEveryPayload) {
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.rows = 1;
  batch.battery = true;
  batch.syncWidget = true;
  batch.deviceWidgets = 3;
  batch.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows + sizeof(BookRow) + sizeof(BatteryWidgetValue) +
                sizeof(SyncWidget) + sizeof(DeviceWidgetBatch);
  EXPECT_TRUE(ReadModel::accepts(batch));
  --batch.bytes;
  EXPECT_FALSE(ReadModel::accepts(batch));
}

TEST(LibrarySync, IntentUsesRegisteredSchedulerAndPersistsChoiceBeforePublication) {
  AccountView account;
  account.ticket = {41, 2};
  account.available = account.syncReady = true;
  account.service = 1;
  publishAccountView(account);
  struct State {
    bool accept = false;
    unsigned requests = 0;
  } state;
  bindLibrarySync({&state, [](void* raw, uint8_t) { return static_cast<State*>(raw)->accept; },
                   [](void* raw, DeliveryTicket owner) {
                     EXPECT_EQ(owner.owner, 41u);
                     ++static_cast<State*>(raw)->requests;
                     return true;
                   }});
  auto& library = offlineLibrary();
  EXPECT_EQ(library.selectService({account.ticket, 1}), CommandStatus::Unavailable);
  EXPECT_EQ(library.accountView().selectedService, 0);
  EXPECT_EQ(library.submit(Intent::Sync), CommandStatus::Unavailable);
  state.accept = true;
  EXPECT_EQ(library.selectService({account.ticket, 1}), CommandStatus::Accepted);
  EXPECT_EQ(library.submit(Intent::Sync), CommandStatus::Accepted);
  EXPECT_EQ(state.requests, 1u);
  EXPECT_EQ(library.selectService({{99, 2}, 0}), CommandStatus::Unavailable);
  EXPECT_EQ(library.accountView().selectedService, 1);
  bindLibrarySync({});
  publishAccountView({});
}

TEST_F(IndexTest, LibraryNativeCapacityAndCountDoNotInventAnAccountTotal) {
  publish(3);
  ReadModel model{index};
  model.setLibraryWidgetSource(nullptr, {7, 1});
  model.setLocalStorage(32000000000ULL, 27800000000ULL);
  WindowBatchRequest batch{};
  batch.count = 1;
  batch.windows[0] = {0, 2, LibraryBytes, WindowSource::LibrarySummary};
  ASSERT_TRUE(model.materializeBatch(batch));
  const auto value = model.window().librarySummary;
  EXPECT_EQ(value.state, CollectionWidgetState::Ready);
  EXPECT_FALSE(value.booksKnown);
  EXPECT_TRUE(value.onCardKnown);
  EXPECT_EQ(value.onCard, 3u);
  EXPECT_TRUE(value.storageKnown);
  EXPECT_EQ(value.freeBytes, 4200000000ULL);
  const auto events = card.events.size();
  for (unsigned i = 0; i < 20; ++i) EXPECT_EQ(model.window().librarySummary.freeBytes, value.freeBytes);
  EXPECT_EQ(card.events.size(), events);
}
TEST_F(IndexTest, LibraryCapacityFailureStaysUnknownAndCannotReviveMissingAccountFields) {
  publish(3);
  ReadModel model{index};
  LibraryWidgetInput source{};
  source.provenance = index.provenance();
  source.state = PersonalState::NotSaved;
  source.books = {999, true};  // NotSaved must suppress even a malformed saved count.
  model.setLibraryWidgetSource(&source, {7, 1});
  model.setLocalStorage(32000000000ULL, UINT64_MAX);
  WindowBatchRequest batch{};
  batch.count = 1;
  batch.windows[0] = {0, 2, LibraryBytes, WindowSource::LibrarySummary};
  ASSERT_TRUE(model.materializeBatch(batch));
  auto value = model.window().librarySummary;
  EXPECT_FALSE(value.booksKnown);
  EXPECT_FALSE(value.storageKnown);
  EXPECT_EQ(value.onCard, 3u);
  model.setLocalStorage(32000000000ULL, 0);
  ASSERT_TRUE(model.materializeBatch(batch));
  value = model.window().librarySummary;
  EXPECT_TRUE(value.storageKnown);
  EXPECT_EQ(value.freeBytes, 32000000000ULL);  // A successful zero-used sample is real.
  EXPECT_FALSE(value.booksKnown);
}

TEST_F(IndexTest, LibraryKeepsResolvedFieldsUntilLocalEvidenceExistsAndHonorsOff) {
  ReadModel model{index};
  LibraryWidgetInput source{};
  source.state = PersonalState::Ready;
  source.books = {2418, true};
  source.onCard = {312, true};
  source.storageKnown = true;
  source.totalBytes = 32000000000ULL;
  source.freeBytes = 4200000000ULL;
  model.setLibraryWidgetSource(&source, {});
  WindowBatchRequest batch{};
  batch.count = 1;
  batch.windows[0] = {0, 2, LibraryBytes, WindowSource::LibrarySummary};
  ASSERT_TRUE(model.materializeBatch(batch));
  EXPECT_EQ(model.window().librarySummary.onCard, 312u);
  EXPECT_EQ(model.window().librarySummary.freeBytes, 4200000000ULL);
  source.state = PersonalState::Off;
  model.setLocalStorage(32000000000ULL, 0);
  ASSERT_TRUE(model.materializeBatch(batch));
  EXPECT_EQ(model.window().librarySummary.state, CollectionWidgetState::Off);
  EXPECT_FALSE(model.window().librarySummary.storageKnown);
  EXPECT_FALSE(model.window().librarySummary.booksKnown);
}

TEST_F(IndexTest, NamedListOnlyProviderPreservesIdentityAcrossPreviewFullPageAndRetirement) {
  publish(2);
  ReadModel model{index};
  SavedSelection saved;
  saved.meta.scopeId = 0x0123456789abcdefULL;
  std::snprintf(saved.meta.scopeCaption.data(), saved.meta.scopeCaption.size(), "Quiet paths");
  BookListSource source{};
  source.context = &saved;
  source.scopePeek = [](void* p, uint64_t id) {
    auto out = SavedSelection::peek(p, WindowSource::NamedList);
    if (id != out.scopeId) out.state = PersonalState::Unsupported;
    return out;
  };
  source.scopeRead = [](void* p, uint64_t id, uint32_t rank, BookRow& out) {
    return id == static_cast<SavedSelection*>(p)->meta.scopeId &&
           SavedSelection::read(p, WindowSource::NamedList, rank, out);
  };
  BookListProjection scratch;
  model.setBookListScratch(&scratch);
  model.setBookListSource(source, {17, 4}, 2026);
  WindowRequest request{0, 3, LibraryBytes, WindowSource::NamedList, WindowPresentation::Preview};
  request.scopeId = saved.meta.scopeId;
  ASSERT_TRUE(model.materialize(request));
  EXPECT_EQ(model.window().count, 3);
  EXPECT_STREQ(model.window().windows[0].scopeCaption.data(), "Quiet paths");
  request.presentation = WindowPresentation::Full;
  request.offset = 12;
  request.limit = 12;
  ASSERT_TRUE(model.materialize(request));
  EXPECT_EQ(model.window().count, 3);
  EXPECT_EQ(model.window().rows[0].key.ordinal, 12u);
  EXPECT_EQ(model.window().windows[0].request.scopeId, saved.meta.scopeId);
  EXPECT_STREQ(model.window().windows[0].scopeCaption.data(), "Quiet paths");
  model.invalidate(Invalidation::Account);
  ASSERT_TRUE(model.materialize(request));
  EXPECT_EQ(model.window().count, 0);
  EXPECT_EQ(model.window().windows[0].availability, Availability::Unsupported);
}
#include "booksync/storage/ProjectionStore.h"
TEST_F(IndexTest, LibraryAcquisitionQueuesExactSavedOrdinalAndRejectsRetiredOwners) {
  leaveLocalLibrary();
  constexpr DeliveryTicket owner{9, 6};
  constexpr ScopeView scope{"server-a", "account-a"};
  ProjectionStore store(owner.owner, owner.epoch, scope);
  CatalogRow catalog;
  std::strcpy(catalog.alias.data(), "7");
  std::strcpy(catalog.title.data(), "Synthetic remote book");
  catalog.fileCount = 1;
  auto& file = catalog.files[0];
  std::strcpy(file.alias.data(), "9");
  std::strcpy(file.format.data(), "epub");
  std::strcpy(file.version.data(), "v1");
  std::strcpy(file.digest.data(), "900150983cd24fb0d6963f7d28e17f72");
  ASSERT_TRUE(store.begin());
  IndexRecord remote;
  remote.title = catalog.title;
  ASSERT_TRUE(store.append(catalog, remote));
  ASSERT_TRUE(store.commit());
  const BookKey key{store.index().provenance(), 0};
  AccountView account;
  account.ticket = owner;
  account.service = account.selectedService = 1;
  account.available = account.syncReady = true;
  publishAccountView(account);
  publishSyncCatalog(scope, owner, true);
  enterLocalLibrary();
  Acquisition acquisition;
  bindLibraryAcquisition(&acquisition);
  auto& library = offlineLibrary();
  DownloadChoices choices;
  library.readDownloadChoices(key, choices);
  ASSERT_EQ(choices.availability, Availability::NotSaved);
  workLocalLibrary();
  library.readDownloadChoices(key, choices);
  ASSERT_EQ(choices.availability, Availability::Ready);
  ASSERT_EQ(choices.count, 1);
  const auto events = card.events.size();
  library.readDownloadChoices(key, choices);
  EXPECT_EQ(card.events.size(), events);
  EXPECT_EQ(library.download(key, 1), CommandStatus::Unavailable);
  ASSERT_EQ(library.download(key, 0), CommandStatus::Accepted);
  const auto publicJob = library.bookDownloadStatus(key).id;
  EXPECT_NE(publicJob, 0u);
  AcquisitionRequest selected;
  ASSERT_TRUE(acquisition.take(selected));
  EXPECT_EQ(selected.book, key);
  EXPECT_EQ(selected.ordinal, 0);
  EXPECT_STREQ(selected.server.data(), "server-a");
  EXPECT_EQ(library.cancelDownload(publicJob + 1), CommandStatus::Unavailable);
  EXPECT_EQ(library.cancelDownload(publicJob), CommandStatus::Accepted);
  acquisition.settled({44, 1, 3, 3, DownloadState::Linking, DownloadError::StorageFailure});
  ASSERT_EQ(library.resumeDownload(publicJob), CommandStatus::Accepted);
  ASSERT_TRUE(acquisition.take(selected));
  EXPECT_EQ(selected.job, 44u);
  acquisition.settled({44, 2, 3, 3, DownloadState::Complete});
  EXPECT_EQ(library.downloadStatus(publicJob).state, DownloadState::Complete);
  account.ticket.epoch++;
  publishAccountView(account);
  EXPECT_EQ(library.cancelDownload(publicJob), CommandStatus::Unavailable);
  EXPECT_EQ(library.downloadStatus(publicJob).id, 0u);
  bindLibraryAcquisition(nullptr);
  leaveLocalLibrary();
  publishAccountView({});
}

// The linked ("On card") count walks every saved row on the UI loop after a
// catalog lands. Re-opening the index and pack for each row held Home/Library
// for ~200 ms per 16 rows on device (20+ s for a full catalog after Full
// refresh). One slice must reuse one reader, not open files per row.
TEST_F(IndexTest, LibraryLinkedCountReusesOneReaderPerSlice) {
  leaveLocalLibrary();
  constexpr DeliveryTicket owner{9, 7};
  constexpr ScopeView scope{"linked-server", "linked-account"};
  constexpr unsigned Rows = 96;
  ProjectionStore store(owner.owner, owner.epoch, scope);
  ASSERT_TRUE(store.begin());
  for (unsigned i = 0; i < Rows; ++i) {
    CatalogRow catalog;
    std::snprintf(catalog.alias.data(), catalog.alias.size(), "%u", 100 + i);
    std::snprintf(catalog.title.data(), catalog.title.size(), "Synthetic row %u", i);
    IndexRecord remote;
    remote.title = catalog.title;
    if (i % 3 == 0) {
      // Every third row is linked; only every sixth file is still on the card.
      std::snprintf(remote.path.data(), remote.path.size(), "/linked/%u.epub", i);
      remote.source.book.bytes[0] = uint8_t(i + 1);
      remote.source.edition.bytes[0] = 2;
      remote.source.revision.bytes[0] = 3;
      if (i % 6 == 0) card.files[remote.path.data()] = "book";
    }
    ASSERT_TRUE(store.append(catalog, remote));
  }
  ASSERT_TRUE(store.commit());
  AccountView account;
  account.ticket = owner;
  account.service = account.selectedService = 1;
  account.available = account.syncReady = true;
  publishAccountView(account);
  publishSyncCatalog(scope, owner, true);
  auto& library = offlineLibrary();
  card.recordEvents = false;
  const auto settle = [&] {
    unsigned calls = 0;
    while ((library.catalogSummary().linked.availability != Availability::Ready ||
            library.catalogPreparation().preparingCatalog) &&
           calls < 4 * Rows) {
      workLocalLibrary();
      ++calls;
    }
    return calls;
  };
  // The first entry builds and persists the author/series directory (S3/host).
  // A re-entry restores it, which cannot prove which files are still on the
  // card, so the Library walks the saved rows itself: the post-refresh path.
  enterLocalLibrary();
  settle();
  leaveLocalLibrary();
  enterLocalLibrary();
  const auto opens = card.opens;
  const unsigned calls = settle();
  const auto opened = card.opens - opens;
  card.recordEvents = true;
  const auto summary = library.catalogSummary();
  ASSERT_EQ(summary.linked.availability, Availability::Ready);
  EXPECT_EQ(summary.linked.value, Rows / 6);
  // Base: two opens (index + pack) for every row. Now: at most one index and
  // one pack reader per slice, plus the Library's own per-call work.
  EXPECT_LT(opened, Rows) << "calls=" << calls;
  EXPECT_LE(opened, 3u * calls) << "calls=" << calls;
  leaveLocalLibrary();
  publishAccountView({});
}

// The Library hub's Discover and Recently added shelves on a saved catalog.
// The X3 has no PSRAM: the hub once took one block holding a full 24-row
// window, a full result page and a request, beside the scan workspace, and
// failed ("Cannot allocate saved catalog shelf workspace") after a boot sync
// left the internal heap split. The shelves keep only their eight rows, and
// without a scan workspace the hub still shows Discover.
TEST_F(IndexTest, LibraryHubShelvesUseSmallBlocksAndDegradeWithoutScanWorkspace) {
  leaveLocalLibrary();
  constexpr DeliveryTicket owner{9, 8};
  constexpr ScopeView scope{"shelf-server", "shelf-account"};
  constexpr unsigned Rows = 40;
  ProjectionStore store(owner.owner, owner.epoch, scope);
  ASSERT_TRUE(store.begin());
  for (unsigned i = 0; i < Rows; ++i) {
    CatalogRow catalog;
    std::snprintf(catalog.alias.data(), catalog.alias.size(), "%u", 200 + i);
    std::snprintf(catalog.title.data(), catalog.title.size(), "Shelf row %u", i);
    IndexRecord remote;
    remote.title = catalog.title;
    ASSERT_TRUE(store.append(catalog, remote));
  }
  ASSERT_TRUE(store.commit());
  AccountView account;
  account.ticket = owner;
  account.service = account.selectedService = 1;
  account.available = account.syncReady = true;
  publishAccountView(account);
  publishSyncCatalog(scope, owner, true);
  auto& library = offlineLibrary();
  card.recordEvents = false;
  WindowBatchRequest hub;
  hub.count = 2;
  hub.windows[0] = {0, 4, LibraryBytes, WindowSource::Random, WindowPresentation::Full};
  hub.windows[1] = {0, 4, LibraryBytes, WindowSource::Recent, WindowPresentation::Full};
  auto settle = [&](LibraryWindow& out) {
    for (unsigned calls = 0; calls < 8 * Rows; ++calls) {
      workLocalLibrary();
      library.readWindow(out);
      if (out.windowCount == 2) return;
    }
  };
  enterLocalLibrary();
  for (unsigned calls = 0; calls < 8 * Rows && library.catalogPreparation().preparingCatalog; ++calls)
    workLocalLibrary();

  largestOwner = 0;
  ASSERT_TRUE(library.requestBatch(hub));
  auto out = std::make_unique<LibraryWindow>();
  settle(*out);
  ASSERT_EQ(out->windowCount, 2);
  EXPECT_EQ(out->windows[0].availability, Availability::Ready);
  EXPECT_EQ(out->windows[0].count, 4);
  EXPECT_EQ(out->windows[1].availability, Availability::Ready);
  EXPECT_EQ(out->windows[1].first, 4);
  EXPECT_EQ(out->windows[1].count, 4);
  EXPECT_EQ(out->count, 8);
  EXPECT_EQ(std::strncmp(out->rows[4].title.data(), "Shelf row ", 10), 0);
  // No block as large as a full window plus a full result page.
  EXPECT_LT(largestOwner, sizeof(LibraryWindow) + sizeof(QueryResult));

  // The scan workspace is refused: Discover still shows, Recently added says so.
  denyNextOwner = true;  // Re-entering the hub releases, then retakes, its blocks.
  ASSERT_TRUE(library.requestBatch(hub));
  denyNextOwner = false;
  settle(*out);
  ASSERT_EQ(out->windowCount, 2);
  EXPECT_EQ(out->windows[0].availability, Availability::Ready);
  EXPECT_EQ(out->windows[0].count, 4);
  EXPECT_EQ(out->windows[1].availability, Availability::Unavailable);
  EXPECT_EQ(out->windows[1].count, 0);
  card.recordEvents = true;
  leaveLocalLibrary();
  publishAccountView({});
}

TEST_F(IndexTest, LibraryRemovalQueuesWorkAndPublishesCachedOpaqueTokens) {
  leaveLocalLibrary();
  publishAccountView({});
  // Production uses hardware entropy. This fixture issues deterministic fresh bytes.
  static uint8_t sequence = 0;
  sequence = 0;
  bindBookFileAccess({[](const char*) { return true; },
                      [](uint8_t* p, size_t n, void*) {
                        for (size_t i = 0; i < n; ++i) p[i] = ++sequence;
                        return true;
                      },
                      nullptr, []() { return true; }});
  Index native({"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
               "/.booksync/device.a", "/.booksync/device.b");
  ASSERT_TRUE(native.begin({7, 1, 0, 0}));
  IndexRecord book;
  std::strcpy(book.path.data(), "/book.epub");
  std::strcpy(book.title.data(), "Synthetic book");
  ASSERT_TRUE(native.append(book));
  ASSERT_TRUE(native.commit());
  card.files["/book.epub"] = "local bytes";
  enterLocalLibrary();
  auto& library = offlineLibrary();
  BookRemovalRequest request;
  request.book = {native.provenance(), 0};
  request.foreground = 41;
  request.operation = 1;
  auto events = card.events.size();
  ASSERT_EQ(library.bookRemoval(request), CommandStatus::Accepted);
  EXPECT_EQ(card.events.size(), events);
  EXPECT_EQ(library.bookRemovalResult().outcome, BookRemovalOutcome::None);
  workLocalLibrary();
  auto ready = library.bookRemovalResult();
  ASSERT_EQ(ready.outcome, BookRemovalOutcome::Ready);
  events = card.events.size();
  library.bookRemovalResult();
  EXPECT_EQ(card.events.size(), events);
  request.action = BookRemovalAction::Remove;
  request.token = ready.token;
  ++request.operation;
  ASSERT_EQ(library.bookRemoval(request), CommandStatus::Accepted);
  EXPECT_TRUE(Storage.exists("/book.epub"));
  workLocalLibrary();
  EXPECT_EQ(library.bookRemovalResult().outcome, BookRemovalOutcome::Removed);
  EXPECT_FALSE(Storage.exists("/book.epub"));
  request.action = BookRemovalAction::Undo;
  ++request.foreground;
  ++request.operation;
  ASSERT_EQ(library.bookRemoval(request), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(library.bookRemovalResult().outcome, BookRemovalOutcome::Stale);
  --request.foreground;
  ++request.operation;
  ASSERT_EQ(library.bookRemoval(request), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(library.bookRemovalResult().outcome, BookRemovalOutcome::Undone);
  EXPECT_EQ(card.files.at("/book.epub"), "local bytes");
  leaveLocalLibrary();
  bindBookFileAccess({});
}
namespace {
TEST_F(IndexTest, DetailEmptyMetadataPagesUseTheSavedProjectionAndDoNoPaintIo) {
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  card.files[record.path.data()] = "synthetic book";
  enterLocalLibrary();
  auto& library = offlineLibrary();
  QueryRequest browsing;
  browsing.requestId = 901;
  browsing.limit = 3;
  browsing.filter.where = QueryWhere::OnDevice;
  ASSERT_TRUE(library.requestQuery(browsing));
  for (unsigned tick = 0; tick < 10; ++tick) workLocalLibrary();
  QueryResult listed;
  library.readQuery(listed);
  ASSERT_EQ(listed.availability, Availability::Ready);
  ASSERT_EQ(listed.count, 1u);
  library.retireQuery(browsing.requestId);  // Covered parent releases only scan scratch.
  DetailRequest request;
  request.book = {runtime.provenance(), 0};
  request.owner = library.accountView().ticket;
  request.request = 11;
  request.operation = 1;
  EXPECT_EQ(library.detailAction(request), CommandStatus::Accepted);
  workLocalLibrary();
  auto detail = library.detailCore();
  ASSERT_EQ(detail.availability, Availability::Ready);
  EXPECT_TRUE(detail.canOpen);
  EXPECT_FALSE(detail.descriptionKnown);
  EXPECT_FALSE(detail.ratingKnown);
  EXPECT_FALSE(detail.savedAgeKnown);
  EXPECT_EQ(detail.pages, 2);
  request.action = DetailAction::Metadata;
  request.page = 1;
  request.operation++;
  request.revision = detail.revision;
  ASSERT_EQ(library.detailAction(request), CommandStatus::Accepted);
  workLocalLibrary();
  detail = library.detailCore();
  EXPECT_EQ(detail.scene, DetailScene::Metadata);
  EXPECT_EQ(detail.page, 1);
  EXPECT_EQ(detail.revision, 2);
  card.events.clear();
  for (unsigned paint = 0; paint < 20; ++paint) {
    library.detailCore();
    library.detailBookRow();
    library.detailText(DetailTextField::Description, 0);
  }
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(library.detailAction(request), CommandStatus::Unavailable);  // stale page revision
  ++browsing.requestId;
  ASSERT_TRUE(library.requestQuery(browsing));
  for (unsigned tick = 0; tick < 10; ++tick) workLocalLibrary();
  library.readQuery(listed);
  EXPECT_EQ(listed.requestId, browsing.requestId);
  EXPECT_EQ(listed.availability, Availability::Ready);
  EXPECT_EQ(listed.count, 1u);
  leaveLocalLibrary();
}
TEST_F(IndexTest, NativeOpenFacadeDistinguishesMissingAndParseFailureAndRejectsOldCompletion) {
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  const BookKey book{runtime.provenance(), 0};
  enterLocalLibrary();
  auto& library = offlineLibrary();
  ASSERT_EQ(library.open(book), CommandStatus::Accepted);
  workLocalLibrary();
  EXPECT_EQ(library.nativeOpenResult().state, NativeOpenState::Missing);
  card.files[record.path.data()] = "not a valid epub";
  ASSERT_EQ(library.open(book), CommandStatus::Accepted);
  workLocalLibrary();
  auto outcome = library.nativeOpenResult();
  EXPECT_EQ(outcome.state, NativeOpenState::Resolved);
  outcome.state = NativeOpenState::Failed;
  auto wrong = outcome;
  --wrong.sequence;
  publishIndexedOpenResult(wrong);
  EXPECT_EQ(library.nativeOpenResult().state, NativeOpenState::Resolved);
  publishIndexedOpenResult(outcome);
  EXPECT_EQ(library.nativeOpenResult().state, NativeOpenState::Failed);
  library.retireOpen(book);
  outcome.state = NativeOpenState::Opened;
  publishIndexedOpenResult(outcome);
  EXPECT_EQ(library.nativeOpenResult().state, NativeOpenState::None);
  leaveLocalLibrary();
}
}  // namespace

#include "booksync/services/BookStatus.h"
#include "booksync/services/ServerAdapter.h"
namespace {
class DetailStatusSource final : public BookStatusSource {
 public:
  bool failApply = false;
  ReadingStatus status = ReadingStatus::Reading;
  bool supports(ReadingStatus value) const override { return value != ReadingStatus::Unknown; }
  bool prepare(ScopeView scope, const CatalogRow&, BookStatusPlan& plan) override {
    plan = {};
    plan.scope = scope;
    plan.before.status = status;
    std::strcpy(plan.paths[0].data(), "/detail-status.journal");
    std::strcpy(plan.paths[1].data(), "/detail-status.journal.tmp");
    std::strcpy(plan.paths[2].data(), "/detail-status.journal.bak");
    std::strcpy(plan.document.data(), "saved-book");
    std::memcpy(plan.proof.data(), "opaque", 6);
    plan.proofBytes = 6;
    return true;
  }
  bool apply(const BookStatusPlan&, ReadingStatus desired, uint64_t) override {
    if (failApply) return false;
    status = desired;
    return true;
  }
  bool acceptsUndo(const BookStatusPlan&, const JournalEntry&) override { return true; }
  bool readingStatusView(ScopeView, const CatalogRow&, ReadingStatus& out) override {
    out = status;
    return true;
  }
};
class DetailAdapter final : public ServerAdapter {
 public:
  DetailStatusSource status;
  Capabilities capabilities() const override {
    Capabilities value;
    value.delivery = value.bookStatus = true;
    return value;
  }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  BookStatusSource* bookStatusSource() override { return &status; }
  bool localCopyClaim(ScopeView, const CatalogRow&, IndexRecord& out) override {
    out = {};
    std::strcpy(out.path.data(), "/detail.epub");
    return true;
  }
  bool resolveCopy(ScopeView scope, const CatalogRow& row, IndexRecord& out) override {
    return localCopyClaim(scope, row, out);
  }
};
TEST_F(IndexTest, DetailActionsUseJournaledStatusAndProtectedRemovalProducers) {
  leaveLocalLibrary();
  publishAccountView({});
  static uint8_t sequence = 0;
  sequence = 0;
  bindBookFileAccess({[](const char*) { return true; },
                      [](uint8_t* p, size_t n, void*) {
                        for (size_t i = 0; i < n; ++i) p[i] = ++sequence;
                        return true;
                      },
                      nullptr, []() { return true; }});
  constexpr DeliveryTicket owner{9, 6};
  constexpr ScopeView scope{"detail-server", "detail-account"};
  ProjectionStore store(owner.owner, owner.epoch, scope);
  CatalogRow catalog;
  std::strcpy(catalog.alias.data(), "saved-book");
  std::strcpy(catalog.title.data(), "Synthetic detail");
  catalog.reading = CatalogReading::InProgress;
  ASSERT_TRUE(store.begin());
  IndexRecord remote;
  remote.title = catalog.title;
  ASSERT_TRUE(store.append(catalog, remote));
  ASSERT_TRUE(store.commit());
  AccountView account;
  account.ticket = owner;
  account.service = account.selectedService = 1;
  account.available = account.syncReady = true;
  publishAccountView(account);
  publishSyncCatalog(scope, owner, true);
  DetailAdapter adapter;
  enterLocalLibrary(&adapter);
  card.files["/detail.epub"] = "book";
  card.files["/detail.epub.bookmarks"] = "keep";
  auto& library = offlineLibrary();
  DetailRequest request;
  request.owner = owner;
  request.book = {store.index().provenance(), 0};
  request.request = 44;
  request.operation = 1;
  ASSERT_EQ(library.detailAction(request), CommandStatus::Accepted);
  workLocalLibrary();
  auto detail = library.detailCore();
  ASSERT_TRUE(detail.canOpen);
  ASSERT_TRUE(detail.canStatus);
  ASSERT_TRUE(detail.canRemove);
  auto command = [&](DetailAction action) {
    request.action = action;
    request.revision = detail.revision;
    request.token = detail.token;
    ++request.operation;
    const auto events = card.events.size();
    EXPECT_EQ(library.detailAction(request), CommandStatus::Accepted);
    EXPECT_EQ(card.events.size(), events);
    workLocalLibrary();
    detail = library.detailCore();
  };
  command(DetailAction::MarkRead);
  EXPECT_EQ(detail.scene, DetailScene::Status);
  EXPECT_EQ(adapter.status.status, ReadingStatus::Finished);
  EXPECT_TRUE(libraryStatusHeld());
  command(DetailAction::Undo);
  EXPECT_EQ(detail.scene, DetailScene::Local);
  EXPECT_EQ(adapter.status.status, ReadingStatus::Reading);
  EXPECT_FALSE(libraryStatusHeld());
  command(DetailAction::MarkRead);
  command(DetailAction::MarkUnread);
  EXPECT_EQ(detail.scene, DetailScene::Status);
  EXPECT_EQ(detail.status, QueryShow::Unread);
  EXPECT_EQ(adapter.status.status, ReadingStatus::Unread);
  adapter.status.failApply = true;
  command(DetailAction::Undo);
  EXPECT_EQ(detail.scene, DetailScene::StatusError);
  EXPECT_TRUE(libraryStatusHeld());
  adapter.status.failApply = false;
  command(DetailAction::Retry);
  EXPECT_EQ(detail.scene, DetailScene::Local);
  EXPECT_FALSE(libraryStatusHeld());
  EXPECT_EQ(adapter.status.status, ReadingStatus::Finished);
  command(DetailAction::PreviewRemoval);
  ASSERT_EQ(detail.scene, DetailScene::Remove);
  ASSERT_NE(detail.token, 0);
  command(DetailAction::Remove);
  ASSERT_EQ(detail.scene, DetailScene::Removed);
  EXPECT_FALSE(Storage.exists("/detail.epub"));
  EXPECT_EQ(card.files.at("/detail.epub.bookmarks"), "keep");
  library.retireBookDetail(request.request);
  workLocalLibrary();
  for (const auto& [path, bytes] : card.files) EXPECT_FALSE(path.ends_with(".payload"));
  EXPECT_EQ(card.files.at("/detail.epub.bookmarks"), "keep");
  leaveLocalLibrary();
  publishAccountView({});
  bindBookFileAccess({});
}
}  // namespace

TEST_F(IndexTest, NetworkParkReleasesHomeOwnerAndRestoresSavedIndex) {
  leaveLocalLibrary();
  card = {};
  Index runtime{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                "/.booksync/device.a",
                "/.booksync/device.b"};
  ASSERT_TRUE(runtime.begin({1, 1, 0, 0}));
  row(0);
  ASSERT_TRUE(runtime.append(record));
  ASSERT_TRUE(runtime.commit());
  enterLocalLibrary();
  ASSERT_TRUE(localLibraryActive());
  parkLocalLibrary();
  EXPECT_FALSE(localLibraryActive());
  enterLocalLibrary();  // A stray Home request cannot reacquire the parked owner.
  EXPECT_FALSE(localLibraryActive());
  workLocalLibrary();
  restoreLocalLibrary();
  ASSERT_TRUE(localLibraryActive());
  EXPECT_EQ(offlineLibrary().snapshot().generation, 1u);
  parkLocalLibrary();
  leaveLocalLibrary();  // Navigation away retires the restore intent too.
  restoreLocalLibrary();
  EXPECT_FALSE(localLibraryActive());
}

TEST_F(IndexTest, TextOnlyBrowseIntentUsesTheExistingOnDeviceCatalogRoute) {
  leaveLocalLibrary();
  auto& library = offlineLibrary();
  WindowSource source = WindowSource::Unknown;
  while (takeSourceBrowseRequest(source)) {
  }
  EXPECT_EQ(library.submit(Intent::BrowseOnDevice), CommandStatus::Accepted);
  ASSERT_TRUE(takeSourceBrowseRequest(source));
  EXPECT_EQ(source, WindowSource::OnDevice);
  EXPECT_FALSE(takeSourceBrowseRequest(source));
  EXPECT_EQ(library.browseSource(WindowSource::Continue), CommandStatus::Unsupported);
}
