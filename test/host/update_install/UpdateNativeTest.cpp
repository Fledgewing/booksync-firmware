#include <gtest/gtest.h>
#include <openssl/evp.h>
#include <openssl/sha.h>

#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "../../fixtures/update_descriptor/Record.h"
#include "booksync/system/UpdateNative.h"
namespace {
using namespace booksync;
using namespace booksync::update;
std::string hexBytes(const uint8_t* data, size_t length) {
  static constexpr char chars[] = "0123456789abcdef";
  std::string out(length * 2, '0');
  for (size_t i = 0; i < length; ++i) {
    out[i * 2] = chars[data[i] >> 4];
    out[i * 2 + 1] = chars[data[i] & 15];
  }
  return out;
}
struct Signer {
  EVP_PKEY* root = nullptr;
  EVP_PKEY* release = nullptr;
  std::array<uint8_t, 32> publicRoot{}, publicRelease{};
  std::string rootHex;
  Signer() {
    // Deliberately synthetic test-only seeds. No production key or credential.
    std::array<uint8_t, 32> one{}, two{};
    one.fill(1);
    two.fill(2);
    root = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, one.data(), one.size());
    release = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, two.data(), two.size());
    size_t n = 32;
    EVP_PKEY_get_raw_public_key(root, publicRoot.data(), &n);
    n = 32;
    EVP_PKEY_get_raw_public_key(release, publicRelease.data(), &n);
    rootHex = hexBytes(publicRoot.data(), 32);
  }
  ~Signer() {
    EVP_PKEY_free(root);
    EVP_PKEY_free(release);
  }
  void sign(EVP_PKEY* key, const uint8_t* bytes, size_t length, uint8_t* signature) {
    auto* ctx = EVP_MD_CTX_new();
    size_t size = 64;
    ASSERT_EQ(EVP_DigestSignInit(ctx, nullptr, nullptr, nullptr, key), 1);
    ASSERT_EQ(EVP_DigestSign(ctx, signature, &size, bytes, length), 1);
    EXPECT_EQ(size, 64u);
    EVP_MD_CTX_free(ctx);
  }
  void artifact(Feed::Release& r) {
    auto* s = r.firmwareSignature;
    s[3] = 1;
    memcpy(s + 4, publicRelease.data(), 32);
    std::string cert = "orbify-release-key-v1\n";
    cert.append(reinterpret_cast<char*>(s), 36);
    sign(root, reinterpret_cast<const uint8_t*>(cert.data()), cert.size(), s + 36);
    std::string artifact = "orbify-artifact-v1\n";
    artifact += r.tagName;
    artifact += '\n';
    artifact += r.firmwareUrl;
    artifact += '\n';
    artifact += r.firmwareSha256;
    artifact += '\n';
    sign(release, reinterpret_cast<const uint8_t*>(artifact.data()), artifact.size(), s + 100);
    r.firmwareSigned = true;
  }
};
struct Flash final : HalUpdateIo {
  static constexpr size_t capacity = 128 * 1024;
  std::array<uint8_t, 3072> table{};
  std::vector<uint8_t> images[2] = {std::vector<uint8_t>(capacity, 0xff), std::vector<uint8_t>(capacity, 0xff)};
  uint8_t current = 0, next = 0;
  unsigned erases = 0, writes = 0, selects = 0, restarts = 0;
  bool eraseOk = true, writeOk = true, corruptReadback = false, selectOk = true, mutateStage = false;
  bool slots(HalUpdateSlots& out) override {
    out = {capacity, 9, current};
    return true;
  }
  bool readLayout(size_t off, uint8_t* data, size_t n) override {
    if (off > table.size() || n > table.size() - off) return false;
    memcpy(data, table.data() + off, n);
    return true;
  }
  bool readSlot(uint8_t index, size_t off, uint8_t* data, size_t n) override {
    if (index > 1 || off > capacity || n > capacity - off) return false;
    memcpy(data, images[index].data() + off, n);
    if (mutateStage && index == current) {
      mutateStage = false;
      auto& bytes = card.files["/.booksync/update.image"];
      bytes[500] ^= 1;
      bytes[65551] ^= 1;
      SHA256(reinterpret_cast<const uint8_t*>(bytes.data()), 65552, reinterpret_cast<uint8_t*>(bytes.data() + 65552));
    }
    if (corruptReadback && writes && index != current && off <= 500 && 500 < off + n) data[500 - off] ^= 1;
    return true;
  }
  bool eraseInactive(size_t off, size_t n) override {
    ++erases;
    if (!eraseOk || off > capacity || n > capacity - off) return false;
    memset(images[1 - current].data() + off, 0xff, n);
    return true;
  }
  bool writeInactive(size_t off, const uint8_t* data, size_t n) override {
    ++writes;
    if (!writeOk || off > capacity || n > capacity - off) return false;
    memcpy(images[1 - current].data() + off, data, n);
    return true;
  }
  bool selectInactive() override {
    ++selects;
    next = uint8_t(1 - current);
    return selectOk;
  }
  void restartUpdate() override { ++restarts; }
  void bootSelected() { current = next; }
};
void put32(uint8_t* bytes, uint32_t value) {
  for (unsigned n = 0; n < 4; ++n) bytes[n] = uint8_t(value >> (8 * n));
}
std::vector<uint8_t> image(const Flash& io, const char* product, const uint8_t* previous = nullptr) {
  std::vector<uint8_t> out(65584, 0);
  out[0] = 0xe9;
  out[1] = 1;
  out[12] = 9;
  out[23] = 1;
  put32(out.data() + 28, 65504);
  memcpy(out.data() + 96, descriptorFixture, sizeof(descriptorFixture));
  auto* descriptor = out.data() + 96;
  SHA256(io.table.data(), io.table.size(), descriptor + 20);
  memset(descriptor + 116, 0, 48);
  memcpy(descriptor + 116, product, strlen(product));
  if (previous) memcpy(descriptor + 84, previous, 32);
  put32(descriptor + 164, descriptorCrc(descriptor, 164));
  uint8_t sum = 0xef;
  for (size_t n = 32; n < 65536; ++n) sum ^= out[n];
  out[65551] = sum;
  SHA256(out.data(), 65552, out.data() + 65552);
  return out;
}
Descriptor metadata(const std::vector<uint8_t>& bytes) {
  Descriptor d;
  EXPECT_TRUE(decodeDescriptor(bytes.data() + 96, 168, d));
  return d;
}
Feed::Release release(Signer& signer, const std::vector<uint8_t>& bytes, const char* product) {
  Feed::Release r{};
  snprintf(r.booksyncVersion, sizeof(r.booksyncVersion), "%s", product);
  snprintf(r.tagName, sizeof(r.tagName), "xteink-v%s+crossink.2.0.0", product);
  snprintf(r.firmwareUrl, sizeof(r.firmwareUrl), "firmware-x4-pro-v%s-crossink.2.0.0.bin", product);
  uint8_t digest[32];
  SHA256(bytes.data(), bytes.size(), digest);
  auto sha = hexBytes(digest, 32);
  memcpy(r.firmwareSha256, sha.c_str(), 65);
  r.firmwareSize = bytes.size();
  r.tagFound = r.booksyncVersionFound = r.firmwareFound = true;
  r.prerelease = true;
  signer.artifact(r);
  return r;
}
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
  f.io.mutateStage = true;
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
