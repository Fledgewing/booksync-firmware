// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeTrust.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <array>
#include <cstring>
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <mbedtls/sha256.h>
#else
#include <openssl/sha.h>
#endif
#include "LiveAdapter.h"
#include "TransportTrust.h"

namespace booksync::server {
namespace {
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 'a' - 'A') : c; }
bool equalLower(std::string_view value, std::string_view expected) {
  if (value.size() != expected.size()) return false;
  for (size_t i = 0; i < value.size(); ++i)
    if (lower(value[i]) != expected[i]) return false;
  return true;
}
bool origin(std::string_view url, std::string_view& host, bool& secure) {
  const auto split = url.find("://");
  if (split == url.npos) return false;
  secure = equalLower(url.substr(0, split), "https");
  if (!secure && !equalLower(url.substr(0, split), "http")) return false;
  for (char c : url)
    if (uint8_t(c) <= 32 || uint8_t(c) == 127) return false;
  auto authority = url.substr(split + 3);
  authority = authority.substr(0, authority.find_first_of("/?#"));
  if (authority.empty() || authority.find('@') != authority.npos) return false;
  std::string_view port;
  if (authority.front() == '[') {
    const auto end = authority.find(']');
    if (end == authority.npos) return false;
    host = authority.substr(1, end - 1);
    const auto tail = authority.substr(end + 1);
    if (!tail.empty()) {
      if (tail.front() != ':') return false;
      port = tail.substr(1);
      if (port.empty()) return false;
    }
  } else {
    const auto colon = authority.find(':');
    host = authority.substr(0, colon);
    if (colon != authority.npos) {
      port = authority.substr(colon + 1);
      if (port.empty()) return false;
    }
  }
  if (!host.empty() && host.back() == '.') host.remove_suffix(1);
  if (host.empty() || host.size() > 255 || host.find_first_of("[]") != host.npos) return false;
  unsigned number = 0;
  for (char c : port) {
    if (c < '0' || c > '9' || number > (65535U - unsigned(c - '0')) / 10) return false;
    number = number * 10 + unsigned(c - '0');
  }
  return port.empty() || number != 0;
}
int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
int base64(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
struct Hash {
#if defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_context state;
  Hash() { mbedtls_sha256_init(&state); }
  ~Hash() { mbedtls_sha256_free(&state); }
  bool begin() { return mbedtls_sha256_starts(&state, 0) == 0; }
  bool add(const uint8_t* data, size_t size) { return mbedtls_sha256_update(&state, data, size) == 0; }
  bool finish(uint8_t* data) { return mbedtls_sha256_finish(&state, data) == 0; }
#else
  SHA256_CTX state{};
  bool begin() { return SHA256_Init(&state) == 1; }
  bool add(const uint8_t* data, size_t size) { return SHA256_Update(&state, data, size) == 1; }
  bool finish(uint8_t* data) { return SHA256_Final(data, &state) == 1; }
#endif
};
bool fingerprint(std::string_view pem, const std::array<uint8_t, 32>& expected) {
  constexpr std::string_view begin = "-----BEGIN CERTIFICATE-----";
  constexpr std::string_view end = "-----END CERTIFICATE-----";
  if (pem.substr(0, begin.size()) != begin) return false;
  const auto close = pem.find(end, begin.size());
  if (close == pem.npos || close == begin.size() || pem[begin.size()] != '\n') return false;
  for (char c : pem.substr(close + end.size()))
    if (c != '\r' && c != '\n') return false;
  const auto body = pem.substr(begin.size() + 1, close - begin.size() - 1);
  Hash hash;
  if (!hash.begin()) return false;
  std::array<int, 4> group{};
  size_t used = 0, total = 0;
  bool padded = false;
  for (char c : body) {
    if (c == '\r' || c == '\n') continue;
    if (padded) return false;
    const int value = c == '=' ? -2 : base64(c);
    if (value == -1) return false;
    group[used++] = value;
    if (used != 4) continue;
    if (group[0] < 0 || group[1] < 0 || (group[2] == -2 && group[3] != -2)) return false;
    uint8_t decoded[3]{uint8_t((group[0] << 2) | (group[1] >> 4)), 0, 0};
    size_t count = 1;
    if (group[2] >= 0) {
      decoded[1] = uint8_t((group[1] << 4) | (group[2] >> 2));
      ++count;
      if (group[3] >= 0) {
        decoded[2] = uint8_t((group[2] << 6) | group[3]);
        ++count;
      } else if ((group[2] & 3) != 0)
        return false;
    } else if ((group[1] & 15) != 0)
      return false;
    if (total == 0 && decoded[0] != 0x30) return false;  // X.509 DER sequence.
    if (!hash.add(decoded, count)) return false;
    total += count;
    padded = count != 3;
    used = 0;
  }
  std::array<uint8_t, 32> actual{};
  return total != 0 && used == 0 && hash.finish(actual.data()) && actual == expected;
}
bool record(std::string_view text, std::string_view& host, std::string_view& pem) {
  if (text.find('\0') != text.npos || text.substr(0, NativeTrust::RecordHeader.size()) != NativeTrust::RecordHeader)
    return false;
  text.remove_prefix(NativeTrust::RecordHeader.size());
  const auto line = text.find('\n');
  if (line == text.npos || line == 0 || line > 255) return false;
  host = text.substr(0, line);
  text.remove_prefix(line + 1);
  if (text.size() < 65 || text[64] != '\n') return false;
  std::array<uint8_t, 32> expected{};
  for (size_t i = 0; i < expected.size(); ++i) {
    const int hi = hex(text[2 * i]), lo = hex(text[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    expected[i] = uint8_t((hi << 4) | lo);
  }
  pem = text.substr(65);
  return fingerprint(pem, expected);
}
}  // namespace
bool httpLoginFingerprint(const HttpLogin& login, std::array<uint8_t, 32>& out) {
  Hash hash;
  const auto add = [&](const auto& field) {
    return hash.add(reinterpret_cast<const uint8_t*>(field.data()), field.size());
  };
  const bool ok =
      hash.begin() && add(login.origin) && add(login.user) && add(login.secret) && add(login.authorizationUser) &&
      add(login.authorizationSecret) && hash.add(reinterpret_cast<const uint8_t*>(&login.owner), sizeof(login.owner)) &&
      hash.add(reinterpret_cast<const uint8_t*>(&login.kind), sizeof(login.kind)) && hash.finish(out.data());
  if (!ok) LOG_ERR("BST", "Cannot fingerprint transport owner");
  return ok;
}
const char* NativeTrust::selectedRoots() const { return bytes_ ? bytes_.get() : defaultTransportRoots(); }
void NativeTrust::reset() {
  bytes_.reset();
  evidence_ = TrustEvidence::PublicRoots;
}
bool NativeTrust::prepare(std::string_view url, Permitted permitted) {
  reset();
  if (!permitted || !permitted()) return false;
  std::string_view host;
  bool secure = false;
  if (!origin(url, host, secure)) {
    LOG_ERR("BST", "Invalid trust origin");
    return false;
  }
  if (!secure || !Storage.exists(Path)) return true;
  auto file = Storage.open(Path, O_RDONLY);
  if (!file) {
    LOG_ERR("BST", "Retained trust cannot be opened");
    return false;
  }
  const auto size = file.fileSize();
  if (size == 0 || size > MaxRecordBytes) {
    const bool closed = file.close();
    evidence_ = TrustEvidence::RejectedAnchor;
    LOG_ERR("BST", "Retained trust has unsupported size");
    return closed;
  }
  const size_t rootsSize = std::strlen(defaultTransportRoots());
  // At most one bounded native record plus the flash-backed public roots. The
  // connection borrows this fallible worker allocation; nothing is on its stack.
  auto bytes = makeUniqueNoThrow<char[]>(rootsSize + size + 1);
  if (!bytes) {
    file.close();
    LOG_ERR("BST", "Cannot allocate retained trust snapshot");
    return false;
  }
  size_t at = 0;
  bool ok = true;
  while (at < size) {
    if (!permitted()) {
      ok = false;
      break;
    }
    const auto n = file.read(bytes.get() + rootsSize + at, std::min<size_t>(256, size - at));
    if (n <= 0) {
      ok = false;
      break;
    }
    at += size_t(n);
  }
  const bool closed = file.close();
  if (!ok || !closed || !permitted()) {
    LOG_ERR("BST", "Retained trust snapshot incomplete");
    return false;
  }
  bytes[rootsSize + size] = 0;
  std::string_view retainedHost, pem;
  if (!record({bytes.get() + rootsSize, size_t(size)}, retainedHost, pem)) {
    evidence_ = TrustEvidence::RejectedAnchor;
    LOG_ERR("BST", "Retained trust rejected; public roots remain verified");
    return true;
  }
  if (!equalLower(host, retainedHost)) return true;
  std::memcpy(bytes.get(), defaultTransportRoots(), rootsSize);
  std::memmove(bytes.get() + rootsSize, pem.data(), pem.size());
  bytes[rootsSize + pem.size()] = 0;
  bytes_ = std::move(bytes);
  evidence_ = TrustEvidence::RetainedAnchor;
  return true;
}
}  // namespace booksync::server
