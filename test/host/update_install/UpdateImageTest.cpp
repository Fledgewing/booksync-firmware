#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>
#include <vector>

#include "../../fixtures/update_descriptor/Record.h"
#include "booksync/system/UpdateImage.h"
namespace {
using namespace booksync::update;
struct ImageBytes {
  std::vector<uint8_t> bytes;
  bool fail = false;
  explicit ImageBytes(bool trailer = true) : bytes(65552 + (trailer ? 32 : 0), 0) {
    bytes[0] = 0xe9;
    bytes[1] = 1;
    bytes[12] = 9;
    bytes[23] = trailer;
    bytes[24 + 3] = 0x3f;  // synthetic data segment
    const uint32_t payload = 65504;
    for (unsigned n = 0; n < 4; ++n) bytes[28 + n] = uint8_t(payload >> (8 * n));
    memcpy(bytes.data() + 96, descriptorFixture, sizeof(descriptorFixture));
    finish();
  }
  void finish() {
    uint8_t checksum = 0xef;
    for (size_t n = 32; n < 65536; ++n) checksum ^= bytes[n];
    bytes[65551] = checksum;
    if (bytes[23]) SHA256(bytes.data(), 65552, bytes.data() + 65552);
  }
  ImageRead input(bool exact = true) {
    return {this, bytes.size(), exact ? bytes.size() : 0, [](void* p, size_t offset, uint8_t* out, size_t length) {
              auto& f = *static_cast<ImageBytes*>(p);
              if (f.fail || offset > f.bytes.size() || length > f.bytes.size() - offset) return false;
              memcpy(out, f.bytes.data() + offset, length);
              return true;
            }};
  }
};
}  // namespace
TEST(UpdateImage, BoundedFileAndSlotReadsProveExactArtifactDigestAndDescriptor) {
  for (bool trailer : {false, true}) {
    ImageBytes f(trailer);
    ImageInspector inspector;
    InspectedImage result;
    ASSERT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Ok);
    uint8_t expected[32];
    SHA256(f.bytes.data(), f.bytes.size(), expected);
    EXPECT_EQ(memcmp(expected, result.digest, 32), 0);
    EXPECT_EQ(result.bytes, f.bytes.size());
    EXPECT_EQ(result.descriptor.board, Board::Pro);
    EXPECT_STREQ(result.descriptor.product, "0.12.0-preview.1");
    auto slot = f.input(false);
    slot.capacity += 1024;  // unused flash tail isn't image data
    EXPECT_EQ(inspector.inspect(slot, 9, result), ImageCheck::Ok);
    EXPECT_EQ(result.bytes, f.bytes.size());
    EXPECT_EQ(memcmp(expected, result.digest, 32), 0);
  }
}
TEST(UpdateImage, WrongChipHeaderLengthReadChecksumAndTrailerRefuse) {
  ImageInspector inspector;
  InspectedImage result;
  ImageBytes f;
  EXPECT_EQ(inspector.inspect(f.input(), 5, result), ImageCheck::Chip);
  f.bytes[1] = 17;
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Header);
  f.bytes[1] = 1;
  f.bytes[28] = 255;
  f.bytes[29] = 255;
  f.bytes[30] = 255;
  f.bytes[31] = 255;
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Size);
  f = ImageBytes();
  f.fail = true;
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Read);
  f = ImageBytes();
  f.bytes[500] ^= 1;
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Checksum);
  f = ImageBytes();
  f.bytes.back() ^= 1;
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Hash);
  f = ImageBytes();
  auto shortFile = f.input();
  --shortFile.exact;
  EXPECT_EQ(inspector.inspect(shortFile, 9, result), ImageCheck::Size);
}
TEST(UpdateImage, MissingAndDuplicateMetadataNeverInheritAnEarlierValidRecord) {
  ImageInspector inspector;
  InspectedImage result;
  ImageBytes f;
  ASSERT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Ok);
  memset(f.bytes.data() + 96, 0, sizeof(descriptorFixture));
  f.finish();
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Metadata);
  f = ImageBytes();
  memcpy(f.bytes.data() + 512, descriptorFixture, sizeof(descriptorFixture));
  f.finish();
  EXPECT_EQ(inspector.inspect(f.input(), 9, result), ImageCheck::Metadata);
}
TEST(UpdateDescriptor, CrossLanguageRecordAndStandardCrcVector) {
  EXPECT_EQ(descriptorCrc(reinterpret_cast<const uint8_t*>("123456789"), 9), 0xcbf43926u);
  Descriptor d;
  ASSERT_TRUE(decodeDescriptor(descriptorFixture, sizeof(descriptorFixture), d));
  EXPECT_EQ(d.layout[0], 42);
  EXPECT_EQ(d.dataCode[0], 7);
  EXPECT_STREQ(d.product, "0.12.0-preview.1");
}
