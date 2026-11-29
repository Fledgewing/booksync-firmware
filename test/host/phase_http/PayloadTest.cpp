#include <HalStorage.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>

#include "booksync/server/bookorbit/PhasePayload.h"
using namespace booksync::server;
namespace {
bool allowed = true;
bool permit() { return allowed; }
struct PayloadTest : testing::Test {
  void SetUp() override {
    card = {};
    allowed = true;
  }
};
}  // namespace
TEST_F(PayloadTest, LargeBodyHasClosedWriterAndLazySingleReaderThatClosesOnLastChunk) {
  PhasePayload p(permit);
  ASSERT_TRUE(p.begin());
  ASSERT_TRUE(p.text(std::string(96 * 1024, 'x')));
  ASSERT_TRUE(p.seal());
  EXPECT_EQ(card.handles, 0);
  auto body = p.body();
  ASSERT_EQ(body.size, 96 * 1024 + 2);
  std::array<uint8_t, 256> chunk{};
  size_t read = 0;
  card.oneReader = true;
  while (read < body.size) {
    const auto n = std::min(chunk.size(), body.size - read);
    ASSERT_EQ(body.read(body.context, read, chunk.data(), n), n);
    read += n;
  }
  EXPECT_EQ(card.handles, 0);
  EXPECT_EQ(card.maxReaders, 1);
}
TEST_F(PayloadTest, PreservesUnicodeEscapesControlsAndRejectsInvalidText) {
  PhasePayload p(permit);
  ASSERT_TRUE(p.begin());
  ASSERT_TRUE(p.text("leaf\n\"\\🌿"));
  ASSERT_TRUE(p.seal());
  EXPECT_EQ(card.files.at("/.booksync/phase.request.tmp"), "\"leaf\\u000a\\\"\\\\🌿\"");
  ASSERT_TRUE(p.begin());
  EXPECT_FALSE(p.text(std::string_view("x\0y", 3)));
  EXPECT_FALSE(p.text("\xc0\x80"));
}
TEST_F(PayloadTest, FailedCloseFullCardRevocationAndOversizeCannotSealARequest) {
  PhasePayload p(permit);
  ASSERT_TRUE(p.begin());
  ASSERT_TRUE(p.raw("prefix"));
  card.full = true;
  EXPECT_FALSE(p.raw("payload"));
  EXPECT_FALSE(p.seal());
  p.close();
  card.full = false;
  ASSERT_TRUE(p.begin());
  ASSERT_TRUE(p.raw("payload"));
  allowed = false;
  EXPECT_FALSE(p.seal());
  EXPECT_EQ(p.body().read, nullptr);
  allowed = true;
  ASSERT_TRUE(p.begin());
  EXPECT_FALSE(p.raw(std::string(PhasePayload::Maximum + 1, 'x')));
}
TEST_F(PayloadTest, WrongOffsetAndReadFaultCannotProduceACompleteUpload) {
  PhasePayload p(permit);
  ASSERT_TRUE(p.begin());
  ASSERT_TRUE(p.raw("payload"));
  ASSERT_TRUE(p.seal());
  auto body = p.body();
  uint8_t out[8]{};
  EXPECT_EQ(body.read(body.context, 1, out, 3), 0u);
  card.fail = int(card.events.size()) + 1;
  EXPECT_EQ(body.read(body.context, 0, out, 3), 0u);
}
