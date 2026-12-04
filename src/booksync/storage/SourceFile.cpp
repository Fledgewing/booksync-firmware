// SPDX-License-Identifier: GPL-3.0-or-later
#include "SourceFile.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>
#if defined(BOOKSYNC_POSIX)
#include <wolfssl/wolfcrypt/sha256.h>
#elif defined(ARDUINO) && !defined(SIMULATOR)
#include <mbedtls/sha256.h>
#elif defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

namespace booksync::storage {
struct SourceFile::Hash {
#if defined(BOOKSYNC_POSIX)
  wc_Sha256 state{};
  bool initialized = false;
  ~Hash() {
    if (initialized) wc_Sha256Free(&state);
  }
  bool begin() {
    if (initialized) wc_Sha256Free(&state);
    initialized = wc_InitSha256(&state) == 0;
    return initialized;
  }
  bool add(const uint8_t* p, size_t n) { return initialized && wc_Sha256Update(&state, p, n) == 0; }
  bool finish(uint8_t* p) { return initialized && wc_Sha256Final(&state, p) == 0; }
#elif defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_context state;
  Hash() { mbedtls_sha256_init(&state); }
  ~Hash() { mbedtls_sha256_free(&state); }
  bool begin() { return mbedtls_sha256_starts(&state, 0) == 0; }
  bool add(const uint8_t* p, size_t n) { return mbedtls_sha256_update(&state, p, n) == 0; }
  bool finish(uint8_t* p) { return mbedtls_sha256_finish(&state, p) == 0; }
#elif defined(__APPLE__)
  CC_SHA256_CTX state{};
  bool begin() { return CC_SHA256_Init(&state) == 1; }
  bool add(const uint8_t* p, size_t n) { return CC_SHA256_Update(&state, p, static_cast<CC_LONG>(n)) == 1; }
  bool finish(uint8_t* p) { return CC_SHA256_Final(p, &state) == 1; }
#else
  // OpenSSL owns this native-host-only opaque context. It cannot live in
  // application stack/static storage; allocation failure is reported by begin.
  EVP_MD_CTX* state = EVP_MD_CTX_new();
  ~Hash() { EVP_MD_CTX_free(state); }
  bool begin() { return state && EVP_DigestInit_ex(state, EVP_sha256(), nullptr) == 1; }
  bool add(const uint8_t* p, size_t n) { return state && EVP_DigestUpdate(state, p, n) == 1; }
  bool finish(uint8_t* p) {
    unsigned bytes = 0;
    return state && EVP_DigestFinal_ex(state, p, &bytes) == 1 && bytes == 32;
  }
#endif
};
SourceFile::SourceFile(const BindingView& binding, Closed closed, void* context)
    : source_(binding.source), closed_(closed), context_(context) {
  valid_ = valid(source_) && closed && !binding.scope.server.empty() && !binding.scope.account.empty() &&
           !binding.path.empty() && binding.path.front() == '/' && binding.path.size() < path_.size() &&
           binding.path.find('\0') == binding.path.npos;
  if (valid_) std::memcpy(path_.data(), binding.path.data(), binding.path.size());
}
SourceFile::SourceFile(Closed closed, void* context) : closed_(closed), context_(context), probe_(true) {}
SourceFile::~SourceFile() = default;
bool SourceFile::lookupDigest(std::initializer_list<std::string_view> fields, Revision& output) {
  output = {};
  Hash hash;
  static_assert(sizeof(Hash) <= 256);
  if (!hash.begin()) {
    LOG_ERR("BSE", "Lookup digest initialization failed");
    return false;
  }
  for (auto field : fields) {
    uint8_t size[8];
    for (unsigned i = 0; i < 8; ++i) size[i] = uint8_t(uint64_t(field.size()) >> (8 * i));
    if (!hash.add(size, sizeof(size)) || !hash.add(reinterpret_cast<const uint8_t*>(field.data()), field.size())) {
      LOG_ERR("BSE", "Lookup digest update failed");
      return false;
    }
  }
  if (!hash.finish(output.bytes.data())) {
    LOG_ERR("BSE", "Lookup digest completion failed");
    return false;
  }
  return true;
}
bool SourceFile::verify(const SourceIdentity& source, std::string_view path) {
  if (!valid_ || source != source_ || path != path_.data()) {
    LOG_ERR("BSE", "Closed source binding unavailable");
    return false;
  }
  Revision actual;
  const bool ok = fingerprint(path_.data(), actual) && actual == source_.revision;
  if (!ok) LOG_ERR("BSE", "Source revision or closed-file proof changed");
  return ok;
}
bool SourceFile::fingerprint(const char* path, Revision& output) {
  output = {};
  if ((!valid_ && !probe_) || !closed_ || !path || path[0] != '/' || std::strlen(path) > 1024 || !closed_(context_)) {
    LOG_ERR("BSE", "Closed file fingerprint unavailable");
    return false;
  }
  if (!hash_) {
    // At most 256 application-owned bytes, retained for this worker lifetime.
    // The native OpenSSL backend additionally owns its opaque host context.
    // Fallible allocation avoids an embedded hash context on nested task frames.
    static_assert(sizeof(Hash) <= 256);
    hash_ = makeUniqueNoThrow<Hash>();
    if (!hash_) {
      LOG_ERR("BSE", "Cannot allocate source verification state");
      return false;
    }
  }
  if (!hash_->begin()) {
    LOG_ERR("BSE", "Source digest initialization failed");
    return false;
  }
  FsFile file = Storage.open(path, O_RDONLY);
  if (!file) {
    LOG_ERR("BSE", "Source verification open failed");
    return false;
  }
#if SIZE_MAX < UINT64_MAX
  const auto size = file.fileSize64();
#else
  const auto size = file.fileSize();
#endif
  auto remaining = size;
  bool ok = true;
  while (remaining) {
    const auto count = std::min<uint64_t>(remaining, buffer_.size());
    if (!closed_(context_) || file.read(buffer_.data(), count) != static_cast<int>(count) ||
        !hash_->add(buffer_.data(), count)) {
      ok = false;
      break;
    }
    remaining -= count;
  }
  // Check both framing and content; a short read or changed length cannot become
  // proof, even when the available prefix happened to match a saved digest.
  uint8_t extra;
#if SIZE_MAX < UINT64_MAX
  ok = ok && file.fileSize64() == size && file.read(&extra, 1) == 0;
#else
  ok = ok && file.fileSize() == size && file.read(&extra, 1) == 0;
#endif
  const bool closed = file.close();
  Revision actual;
  ok = ok && closed && closed_(context_) && hash_->finish(actual.bytes.data());
  if (ok)
    output = actual;
  else
    LOG_ERR("BSE", "Complete closed file digest unavailable");
  return ok;
}
bool SourceFile::begin(const SourceIdentity& source, std::string_view path) {
  result_ = Step::Unavailable;
  offset_ = size_ = 0;
  sized_ = false;
  if (!valid_ || source != source_ || path != path_.data() || !closed_(context_)) {
    LOG_ERR("BSE", "Cooperative source binding unavailable");
    return false;
  }
  if (!hash_) hash_ = makeUniqueNoThrow<Hash>();
  if (!hash_ || !hash_->begin()) {
    LOG_ERR("BSE", "Cannot initialize cooperative source digest");
    return false;
  }
  result_ = Step::Working;
  return true;
}
SourceFile::Step SourceFile::step(uint16_t allowance) {
  if (result_ != Step::Working || !allowance) return result_;
  if (!closed_(context_)) {
    LOG_ERR("BSE", "Source admission changed between digest steps");
    return result_ = Step::Unavailable;
  }
  FsFile file = Storage.open(path_.data(), O_RDONLY);
  if (!file) {
    LOG_ERR("BSE", "Cooperative source open failed");
    return result_ = Step::Unavailable;
  }
#if SIZE_MAX < UINT64_MAX
  const auto length = file.fileSize64();
#else
  const auto length = file.fileSize();
#endif
  if (!sized_) {
    size_ = length;
    sized_ = true;
  }
  bool ok = length == size_;
  if (ok && offset_) {
#if defined(ARDUINO) && !defined(SIMULATOR)
    ok = file.seek64(offset_);
#else
    ok = file.seekSet(static_cast<size_t>(offset_));
#endif
  }
  const auto count =
      static_cast<size_t>(std::min<uint64_t>(size_ - offset_, std::min<size_t>(allowance, buffer_.size())));
  if (ok && count) {
    ok = closed_(context_) && file.read(buffer_.data(), count) == static_cast<int>(count) &&
         hash_->add(buffer_.data(), count);
    if (ok) offset_ += count;
  }
  uint8_t extra = 0;
  if (ok && offset_ == size_) ok = file.read(&extra, 1) == 0;
  const bool didClose = file.close();
  if (!ok || !didClose || !closed_(context_)) {
    LOG_ERR("BSE", "Cooperative source content or closed-file proof changed");
    return result_ = length != size_ ? Step::Mismatch : Step::Unavailable;
  }
  if (offset_ == size_) {
    Revision actual;
    if (!hash_->finish(actual.bytes.data())) {
      LOG_ERR("BSE", "Cooperative source digest failed");
      return result_ = Step::Unavailable;
    }
    result_ = actual == source_.revision ? Step::Verified : Step::Mismatch;
    if (result_ == Step::Mismatch) LOG_ERR("BSE", "Cooperative source revision mismatch");
  }
  return result_;
}
}  // namespace booksync::storage
