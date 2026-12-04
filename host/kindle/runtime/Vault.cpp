// SPDX-License-Identifier: GPL-3.0-or-later
#include "Vault.h"

#include <HalStorage.h>
#include <Logging.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wolfssl/wolfcrypt/aes.h>
#include <wolfssl/wolfcrypt/hmac.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/sha256.h>

#include <cerrno>
#include <cstring>
#include <string>
namespace booksync::posix {
void wipe(void* data, size_t n) {
  auto* p = static_cast<volatile uint8_t*>(data);
  while (n--) *p++ = 0;
}
namespace {
bool metadata(int fd) {
  struct stat st{};
  return !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_nlink == 1 &&
         (st.st_mode & 0777) == 0600;
}
bool transfer(int fd, void* data, size_t n, bool write) {
  auto* p = static_cast<uint8_t*>(data);
  while (n) {
    auto r = write ? ::write(fd, p, n) : ::read(fd, p, n);
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) return false;
    p += r;
    n -= r;
  }
  return true;
}
bool barrier(int fd) {
  int rc;
  do {
    rc = fsync(fd);
  } while (rc < 0 && errno == EINTR);
  return rc == 0;
}
}  // namespace
Vault::~Vault() {
  if (directory_ >= 0) close(directory_);
  wipe(key_.data(), key_.size());
  wipe(buffer_.data(), buffer_.size());
}
bool Vault::open(const char* path, std::string_view device) {
  if (directory_ >= 0 || device.empty() || device.size() > 256 || !HalStorage::validPath(path)) return false;
  int dir = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  std::string rest(path + 1);
  size_t at = 0;
  while (dir >= 0 && at < rest.size()) {
    struct stat st{};
    if (fstat(dir, &st) || (st.st_uid != 0 && st.st_uid != geteuid()) ||
        ((st.st_mode & 022) && !(st.st_mode & S_ISVTX))) {
      close(dir);
      return false;
    }
    const auto end = rest.find('/', at);
    const auto part = rest.substr(at, end - at);
    int next = openat(dir, part.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    close(dir);
    dir = next;
    if (end == std::string::npos) break;
    at = end + 1;
  }
  if (dir < 0) return false;
  struct stat st{};
  if (fstat(dir, &st) || st.st_uid != geteuid() || (st.st_mode & 0777) != 0700) {
    close(dir);
    return false;
  }
  // A random install seed AND device identity feed HKDF; identity alone is public.
  std::array<uint8_t, 32> seed{};
  int fd = openat(dir, "vault.seed", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0 && errno == ENOENT) {
    WC_RNG rng{};
    bool ok = wc_InitRng(&rng) == 0;
    if (ok) {
      ok = wc_RNG_GenerateBlock(&rng, seed.data(), seed.size()) == 0;
      wc_FreeRng(&rng);
    }
    fd = ok ? openat(dir, "vault.seed", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600) : -1;
    ok = fd >= 0 && metadata(fd) && transfer(fd, seed.data(), seed.size(), true) && barrier(fd);
    if (fd >= 0 && close(fd)) ok = false;
    if (!ok || !barrier(dir)) {
      wipe(seed.data(), seed.size());
      close(dir);
      return false;
    }
    fd = openat(dir, "vault.seed", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  }
  uint8_t extra = 0;
  bool ok = fd >= 0 && metadata(fd) && transfer(fd, seed.data(), seed.size(), false) && read(fd, &extra, 1) == 0;
  if (fd >= 0 && close(fd)) ok = false;
  static constexpr uint8_t info[] = "BookSync vault v1";
  if (ok)
    ok = wc_HKDF(WC_SHA256, seed.data(), seed.size(), reinterpret_cast<const uint8_t*>(device.data()), device.size(),
                 info, sizeof(info) - 1, key_.data(), key_.size()) == 0;
  wipe(seed.data(), seed.size());
  if (!ok) {
    close(dir);
    LOG_ERR("VAULT", "Private seed unavailable");
    return false;
  }
  // A crash may leave a nonauthoritative stage. Remove only a protected owned
  // regular stage while the composing daemon holds its process lock.
  int stage = openat(dir, "vault.partial", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  if (stage >= 0) {
    bool safe = metadata(stage);
    if (::close(stage)) safe = false;
    if (!safe || unlinkat(dir, "vault.partial", 0) || !barrier(dir)) {
      wipe(key_.data(), key_.size());
      ::close(dir);
      return false;
    }
  } else if (errno != ENOENT) {
    wipe(key_.data(), key_.size());
    ::close(dir);
    return false;
  }
  directory_ = dir;
  return true;
}
bool Vault::installationId(std::array<char, 65>& out) const {
  if (directory_ < 0) return false;
  static constexpr char Domain[] = "booksync/reader-device-id/v1";
  wc_Sha256 hash{};
  std::array<uint8_t, 32> digest{};
  if (wc_InitSha256(&hash)) return false;
  bool ok = !wc_Sha256Update(&hash, reinterpret_cast<const uint8_t*>(Domain), sizeof(Domain) - 1) &&
            !wc_Sha256Update(&hash, key_.data(), key_.size()) && !wc_Sha256Final(&hash, digest.data());
  wc_Sha256Free(&hash);
  if (!ok) return false;
  static constexpr char Hex[] = "0123456789abcdef";
  for (size_t i = 0; i < digest.size(); ++i) {
    out[i * 2] = Hex[digest[i] >> 4];
    out[i * 2 + 1] = Hex[digest[i] & 15];
  }
  out[64] = 0;
  wipe(digest.data(), digest.size());
  return true;
}
bool Vault::save(std::string_view aad, std::span<const uint8_t> secret) {
  if (directory_ < 0 || secret.empty() || secret.size() > Maximum || aad.empty() || aad.size() > 1024) return false;
  // Layout: authenticated format marker, random 96-bit nonce, ciphertext, 128-bit tag.
  memcpy(buffer_.data(), "BSV1", 4);
  WC_RNG rng{};
  bool ok = wc_InitRng(&rng) == 0;
  if (ok) {
    ok = wc_RNG_GenerateBlock(&rng, buffer_.data() + 4, 12) == 0;
    wc_FreeRng(&rng);
  }
  Aes aes{};
  if (ok) ok = wc_AesInit(&aes, nullptr, INVALID_DEVID) == 0;
  if (ok) {
    ok = wc_AesGcmSetKey(&aes, key_.data(), key_.size()) == 0 &&
         wc_AesGcmEncrypt(&aes, buffer_.data() + 16, secret.data(), secret.size(), buffer_.data() + 4, 12,
                          buffer_.data() + 16 + secret.size(), 16, reinterpret_cast<const uint8_t*>(aad.data()),
                          aad.size()) == 0;
    wc_AesFree(&aes);
  }
  int fd = ok ? openat(directory_, "vault.partial", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600) : -1;
  ok = fd >= 0 && metadata(fd) && transfer(fd, buffer_.data(), secret.size() + 32, true) && barrier(fd);
  if (fd >= 0 && close(fd)) ok = false;
  if (ok) ok = !renameat(directory_, "vault.partial", directory_, "vault.bin") && barrier(directory_);
  // Staging is never authoritative; a failed commit remains an unknown outcome.
  if (fd >= 0 && !ok) unlinkat(directory_, "vault.partial", 0);
  wipe(buffer_.data(), buffer_.size());
  if (!ok) LOG_ERR("VAULT", "Secret publication failed");
  return ok;
}
bool Vault::load(std::string_view aad, std::span<uint8_t> output, size_t& bytes) {
  bytes = 0;
  wipe(output.data(), output.size());
  if (directory_ < 0 || aad.empty() || aad.size() > 1024) return false;
  int fd = openat(directory_, "vault.bin", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  struct stat st{};
  bool ok = fd >= 0 && metadata(fd) && !fstat(fd, &st) && st.st_size > 32 &&
            st.st_size <= static_cast<off_t>(buffer_.size()) && static_cast<size_t>(st.st_size - 32) <= output.size();
  if (ok) ok = transfer(fd, buffer_.data(), st.st_size, false);
  if (fd >= 0 && close(fd)) ok = false;
  if (ok) ok = !memcmp(buffer_.data(), "BSV1", 4);
  Aes aes{};
  if (ok) ok = wc_AesInit(&aes, nullptr, INVALID_DEVID) == 0;
  if (ok) {
    auto n = static_cast<size_t>(st.st_size - 32);
    ok = wc_AesGcmSetKey(&aes, key_.data(), key_.size()) == 0 &&
         wc_AesGcmDecrypt(&aes, output.data(), buffer_.data() + 16, n, buffer_.data() + 4, 12, buffer_.data() + 16 + n,
                          16, reinterpret_cast<const uint8_t*>(aad.data()), aad.size()) == 0;
    wc_AesFree(&aes);
    if (ok) bytes = n;
  }
  wipe(buffer_.data(), buffer_.size());
  if (!ok) {
    wipe(output.data(), output.size());
    LOG_ERR("VAULT", "Secret validation failed");
  }
  return ok;
}
}  // namespace booksync::posix
