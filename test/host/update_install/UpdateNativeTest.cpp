#include <gtest/gtest.h>
#include <openssl/evp.h>
#include <openssl/sha.h>

#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "../../fixtures/update_descriptor/Flash.h"
#include "../../fixtures/update_descriptor/Record.h"
#include "../../fixtures/update_descriptor/Signer.h"
#include "booksync/system/UpdateNative.h"
namespace {
using namespace booksync;
using namespace booksync::update;
using update_test::Flash;
using update_test::hexBytes;
using update_test::image;
using update_test::metadata;
using update_test::put32;
using update_test::release;
using update_test::Signer;
struct Fixture {
  Signer signer;
  Flash io;
  std::vector<uint8_t> source = image(io, "0.12.0-preview.1");
  std::vector<uint8_t> target;
  Descriptor build = metadata(source);
  Context context{{false, true, false}, true, true, false, false, true};
  NativeConfig config{build, signer.rootHex.c_str(), &context, [](void* p) { return *static_cast<Context*>(p); }};
  NativePort port{io, config};
  Diagnostics diagnostics;
  Fixture() {
    card = {};
    card.oneReader = true;
    uint8_t digest[32];
    SHA256(source.data(), source.size(), digest);
    target = image(io, "0.12.0-preview.2", digest);
    memcpy(io.images[0].data(), source.data(), source.size());
    card.files["/.booksync/update.image"] = std::string(reinterpret_cast<char*>(target.data()), target.size());
  }
};
}  // namespace
TEST(UpdateNative, VerifiedWriteReadbackBootRecoveryAndAuthorizedReturn) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  auto r = release(f.signer, f.target, "0.12.0-preview.2");
  f.port.selectRelease(r);
  Update owner(f.port.ports(), f.port.device(), f.diagnostics);
  ASSERT_EQ(owner.inspect(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Started);
  EXPECT_EQ(f.io.erases, 0u);
  ASSERT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Started);
  EXPECT_GT(f.io.writes, 0u);
  EXPECT_EQ(f.io.selects, 1u);
  EXPECT_EQ(memcmp(f.io.images[0].data(), f.source.data(), f.source.size()), 0);
  EXPECT_EQ(owner.restart(), Result::Started);
  EXPECT_EQ(f.io.restarts, 1u);
  f.io.bootSelected();
  auto config = f.config;
  config.build = metadata(f.target);
  NativePort next(f.io, config);
  ASSERT_TRUE(next.initialize());
  Update recovered(next.ports(), next.device(), f.diagnostics);
  ASSERT_TRUE(recovered.recover());
  EXPECT_EQ(recovered.receipt().phase, Phase::Complete);
  ASSERT_TRUE(recovered.canReturn());
  const auto writes = f.io.writes;
  ASSERT_EQ(recovered.returnPrevious(), Result::Started);
  EXPECT_EQ(f.io.writes, writes);
  EXPECT_EQ(f.io.next, 0);
  f.io.bootSelected();
  NativePort old(f.io, f.config);
  ASSERT_TRUE(old.initialize());
  Update returned(old.ports(), old.device(), f.diagnostics);
  ASSERT_TRUE(returned.recover());
  EXPECT_EQ(returned.receipt().phase, Phase::Returned);
  EXPECT_FALSE(returned.canReturn());
  EXPECT_LE(card.maxReaders, 1);
  EXPECT_EQ(card.readers, 0);
}
TEST(UpdateNative, EveryHardwareFailureAvoidsUnverifiedBootSelection) {
  for (unsigned failure = 0; failure < 3; ++failure) {
    Fixture f;
    ASSERT_TRUE(f.port.initialize());
    auto r = release(f.signer, f.target, "0.12.0-preview.2");
    f.port.selectRelease(r);
    if (failure == 0) f.io.eraseOk = false;
    if (failure == 1) f.io.writeOk = false;
    if (failure == 2) f.io.corruptReadback = true;
    Update owner(f.port.ports(), f.port.device(), f.diagnostics);
    EXPECT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Failed);
    EXPECT_EQ(f.io.selects, 0u);
    EXPECT_EQ(memcmp(f.io.images[0].data(), f.source.data(), f.source.size()), 0);
  }
}
TEST(UpdateNative, ChangedStageAndInvalidSignatureNeverErase) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  auto r = release(f.signer, f.target, "0.12.0-preview.2");
  f.port.selectRelease(r);
  Update owner(f.port.ports(), f.port.device(), f.diagnostics);
  r.firmwareSignature[120] ^= 1;
  EXPECT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Trust);
  EXPECT_EQ(f.io.erases, 0u);
  r.firmwareSignature[120] ^= 1;
  card.files["/.booksync/update.image"][500] ^= 1;
  EXPECT_NE(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Started);
  EXPECT_EQ(f.io.erases, 0u);
}
TEST(UpdateNative, RootProofAndExactSignedReturnAttestationAreRequired) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  auto r = release(f.signer, f.target, "0.12.0-preview.2");
  f.port.selectRelease(r);
  Update owner(f.port.ports(), f.port.device(), f.diagnostics);
  ASSERT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Started);
  f.io.bootSelected();
  auto config = f.config;
  config.build = metadata(f.target);
  NativePort next(f.io, config);
  ASSERT_TRUE(next.initialize());
  Update recovered(next.ports(), next.device(), f.diagnostics);
  ASSERT_TRUE(recovered.recover());
  ASSERT_TRUE(recovered.canReturn());
  card.files["/.booksync/update.slot1.proof"][300] ^= 1;
  EXPECT_FALSE(recovered.canReturn());
}
TEST(UpdateNative, StructurallyValidChangedBytesAreRejectedAgainBeforeErase) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  auto r = release(f.signer, f.target, "0.12.0-preview.2");
  f.port.selectRelease(r);
  Update owner(f.port.ports(), f.port.device(), f.diagnostics);
  f.io.mutateStage = [] {
    auto& bytes = card.files["/.booksync/update.image"];
    bytes[500] ^= 1;
    bytes[65551] ^= 1;
    SHA256(reinterpret_cast<const uint8_t*>(bytes.data()), 65552, reinterpret_cast<uint8_t*>(bytes.data() + 65552));
  };
  EXPECT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Failed);
  EXPECT_EQ(f.io.erases, 0u);
  EXPECT_EQ(f.io.selects, 0u);
}
TEST(UpdateNative, FailedSelectionCanOnlyBeReconciledFromActualNextBoot) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  auto r = release(f.signer, f.target, "0.12.0-preview.2");
  f.port.selectRelease(r);
  Update owner(f.port.ports(), f.port.device(), f.diagnostics);
  f.io.selectOk = false;
  ASSERT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview), Result::Failed);
  EXPECT_FALSE(owner.recover());
  f.io.bootSelected();
  auto config = f.config;
  config.build = metadata(f.target);
  NativePort next(f.io, config);
  ASSERT_TRUE(next.initialize());
  Update recovered(next.ports(), next.device(), f.diagnostics);
  ASSERT_TRUE(recovered.recover());
  EXPECT_EQ(recovered.receipt().phase, Phase::Complete);
}
TEST(UpdateNative, SignedFilenameCannotOverrideActualBoardOrProduct) {
  for (bool wrongBoard : {false, true}) {
    Fixture f;
    if (wrongBoard) {
      f.target[96 + 17] = 2;
      put32(f.target.data() + 96 + 164, descriptorCrc(f.target.data() + 96, 164));
      uint8_t sum = 0xef;
      for (size_t n = 32; n < 65536; ++n) sum ^= f.target[n];
      f.target[65551] = sum;
      SHA256(f.target.data(), 65552, f.target.data() + 65552);
      card.files["/.booksync/update.image"] = std::string(reinterpret_cast<char*>(f.target.data()), f.target.size());
    }
    ASSERT_TRUE(f.port.initialize());
    auto r = release(f.signer, f.target, wrongBoard ? "0.12.0-preview.2" : "0.12.0-preview.3");
    f.port.selectRelease(r);
    Update owner(f.port.ports(), f.port.device(), f.diagnostics);
    EXPECT_EQ(owner.install(r, {"0.12.0-preview.1", ""}, update_pick::Channel::Preview),
              wrongBoard ? Result::Board : Result::Incomplete);
    EXPECT_EQ(f.io.erases, 0u);
  }
}

TEST(UpdateNative, FailedReinitializationRevokesPriorDeviceReadiness) {
  Fixture f;
  ASSERT_TRUE(f.port.initialize());
  f.io.table[0] ^= 1;
  EXPECT_FALSE(f.port.initialize());
  Image out;
  auto ports = f.port.ports();
  EXPECT_FALSE(ports.lockImage(ports.context, true, out));
  EXPECT_FALSE(ports.bootImage(ports.context, out));
  EXPECT_EQ(f.io.erases, 0u);
  EXPECT_EQ(f.io.selects, 0u);
}
TEST(UpdateNative, InvalidExecutingDescriptorRefusesBeforeImageAccess) {
  Fixture f;
  auto config = f.config;
  memset(config.build.product, 'a', sizeof(config.build.product));
  NativePort port(f.io, config);
  EXPECT_FALSE(port.initialize());
  EXPECT_EQ(f.io.erases, 0u);
}
