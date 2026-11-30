// Synthetic host/scenario signing helper. Never linked into production firmware.
#pragma once
#include <openssl/evp.h>
#include <openssl/sha.h>

#include <array>
#include <cstring>
#include <string>

#include "booksync/system/Feed.h"
namespace update_test {
using booksync::Feed;
inline std::string hexBytes(const uint8_t* data, size_t length) {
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
  bool sign(EVP_PKEY* key, const uint8_t* bytes, size_t length, uint8_t* signature) {
    auto* ctx = EVP_MD_CTX_new();
    size_t size = 64;
    const bool ok = ctx && key && EVP_DigestSignInit(ctx, nullptr, nullptr, nullptr, key) == 1 &&
                    EVP_DigestSign(ctx, signature, &size, bytes, length) == 1 && size == 64;
    EVP_MD_CTX_free(ctx);
    return ok;
  }
  bool artifact(Feed::Release& r) {
    auto* s = r.firmwareSignature;
    s[3] = 1;
    memcpy(s + 4, publicRelease.data(), 32);
    std::string cert = "orbify-release-key-v1\n";
    cert.append(reinterpret_cast<char*>(s), 36);
    if (!sign(root, reinterpret_cast<const uint8_t*>(cert.data()), cert.size(), s + 36)) return false;
    std::string artifact = "orbify-artifact-v1\n";
    artifact += r.tagName;
    artifact += '\n';
    const char* slash = strrchr(r.firmwareUrl, '/');
    artifact += slash ? slash + 1 : r.firmwareUrl;
    artifact += '\n';
    artifact += r.firmwareSha256;
    artifact += '\n';
    r.firmwareSigned = sign(release, reinterpret_cast<const uint8_t*>(artifact.data()), artifact.size(), s + 100);
    return r.firmwareSigned;
  }
};
inline std::string releaseFeed(const Feed::Release& r) {
  const char* slash = strrchr(r.firmwareUrl, '/');
  const char* asset = slash ? slash + 1 : r.firmwareUrl;
  return "[{\"tag_name\":\"" + std::string(r.tagName) + "\",\"booksync_version\":\"" + r.booksyncVersion +
         "\",\"prerelease\":true,\"draft\":false,\"assets\":[{\"name\":\"" + asset + "\",\"browser_download_url\":\"" +
         r.firmwareUrl + "\",\"size\":" + std::to_string(r.firmwareSize) + ",\"sha256\":\"" + r.firmwareSha256 +
         "\",\"orbify_signature\":\"" + hexBytes(r.firmwareSignature, 164) + "\"}]}]";
}
inline std::string feedSignature(Signer& signer, const std::string& body) {
  Feed::Release r{};
  strcpy(r.tagName, "xteink-feed");
  strcpy(r.firmwareUrl, "releases.json");
  uint8_t digest[32];
  SHA256(reinterpret_cast<const uint8_t*>(body.data()), body.size(), digest);
  strcpy(r.firmwareSha256, hexBytes(digest, 32).c_str());
  if (!signer.artifact(r)) return {};
  return "release-key " + hexBytes(r.firmwareSignature, 100) + "\n" + hexBytes(r.firmwareSignature + 100, 64) +
         "  releases.json\n";
}
}  // namespace update_test
