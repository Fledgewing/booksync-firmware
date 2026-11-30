#include <gtest/gtest.h>

#include <array>
#include <cstring>

#include "booksync/system/UpdateDescriptor.h"
namespace {
using namespace booksync::update;
using Record = std::array<uint8_t, descriptorBytes>;
void checksum(Record& r) {
  auto crc = descriptorCrc(r.data(), r.size() - 4);
  for (unsigned n = 0; n < 4; ++n) r[r.size() - 4 + n] = uint8_t(crc >> (8 * n));
}
Record record() {
  Record r{};
  const uint8_t marker[16] = {'B', 'K', 'S', 'Y', 'N', 'C', '-', 'O', 'T', 'A', '-', 'V', '1', ':', 0xa5, 0x5a};
  memcpy(r.data(), marker, sizeof(marker));
  r[16] = 1;
  r[17] = 1;
  r[20] = 42;
  r[52] = 7;
  memcpy(r.data() + 116, "0.12.0-preview.1", 16);
  checksum(r);
  return r;
}
}  // namespace
TEST(UpdateDescriptor, EveryChunkBoundaryFindsSignedImageMetadata) {
  const auto r = record();
  for (size_t split = 0; split <= r.size(); ++split) {
    DescriptorScan scan;
    const uint8_t noise[4] = {0, 'B', 0xff, 0};
    scan.feed(noise, sizeof(noise));
    scan.feed(r.data(), split);
    scan.feed(r.data() + split, r.size() - split);
    Descriptor d;
    ASSERT_TRUE(scan.complete(d)) << split;
    EXPECT_EQ(d.board, Board::Pro);
    EXPECT_EQ(d.layout[0], 42);
    EXPECT_STREQ(d.product, "0.12.0-preview.1");
  }
}
TEST(UpdateDescriptor, MissingTruncatedCorruptDuplicateOrUnknownRecordRefuses) {
  auto valid = record();
  for (size_t length = 0; length < valid.size(); ++length) {
    DescriptorScan scan;
    scan.feed(valid.data(), length);
    Descriptor d;
    EXPECT_FALSE(scan.complete(d));
  }
  for (size_t i = 0; i < valid.size(); ++i) {
    auto corrupt = valid;
    corrupt[i] ^= 1;
    DescriptorScan scan;
    scan.feed(corrupt.data(), corrupt.size());
    Descriptor d;
    EXPECT_FALSE(scan.complete(d)) << i;
  }
  for (unsigned field : {16u, 17u, 18u, 19u, 20u}) {
    auto unknown = valid;
    unknown[field] = field == 17 ? 9 : field == 20 ? 0 : 2;
    checksum(unknown);
    Descriptor d;
    EXPECT_FALSE(decodeDescriptor(unknown.data(), unknown.size(), d));
  }
  DescriptorScan duplicate;
  duplicate.feed(valid.data(), valid.size());
  duplicate.feed(valid.data(), valid.size());
  Descriptor d;
  EXPECT_FALSE(duplicate.complete(d));
}
TEST(UpdateDescriptor, IncidentalParserMagicCannotReplaceAValidRecord) {
  auto r = record();
  DescriptorScan scan;
  scan.feed(r.data(), 16);
  const uint8_t zero[200]{};
  scan.feed(zero, sizeof(zero));
  scan.feed(r.data(), r.size());
  scan.feed(r.data(), 16);
  Descriptor d;
  EXPECT_TRUE(scan.complete(d));
}
TEST(UpdateDescriptor, ReturnNeedsExactAuthorizedDigestLayoutBoardAndKnownCode) {
  const auto r = record();
  Descriptor current, previous;
  ASSERT_TRUE(decodeDescriptor(r.data(), r.size(), current));
  previous = current;
  uint8_t digest[32]{5};
  EXPECT_FALSE(permitsReturn(current, previous, digest));
  memcpy(current.returnDigest, digest, 32);
  EXPECT_TRUE(permitsReturn(current, previous, digest));
  digest[1] ^= 1;
  EXPECT_FALSE(permitsReturn(current, previous, digest));
  digest[1] ^= 1;
  previous.dataCode[0] ^= 1;
  EXPECT_FALSE(permitsReturn(current, previous, digest));
  previous = current;
  previous.layout[0] ^= 1;
  EXPECT_FALSE(permitsReturn(current, previous, digest));
  previous = current;
  previous.board = Board::Classic;
  EXPECT_FALSE(permitsReturn(current, previous, digest));
  previous = current;
  memset(current.dataCode, 0, 32);
  memset(previous.dataCode, 0, 32);
  EXPECT_FALSE(permitsReturn(current, previous, digest));
}
