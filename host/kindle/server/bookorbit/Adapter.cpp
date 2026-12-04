// SPDX-License-Identifier: GPL-3.0-or-later
#include "Adapter.h"

#include <Logging.h>
#include <Memory.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wolfssl/wolfcrypt/md5.h>

#include <cstring>

#include "Vault.h"
namespace booksync::server {
PosixAdapter::PosixAdapter(const posix::HttpOptions& options, const std::atomic<bool>& cancel)
    : http_(options, cancel) {}
PosixAdapter::~PosixAdapter() {
  catalog_.cancel();
  posix::wipe(user_.data(), user_.size());
  posix::wipe(key_.data(), key_.size());
  posix::wipe(origin_.data(), origin_.size());
}
std::string PosixAdapter::headers() const {
  return "Accept: application/json\r\nx-auth-user: " + user_ + "\r\nx-auth-key: " + key_ + "\r\n";
}
AuthResult PosixAdapter::restoreLogin(const CredentialCapture& input) {
  posix::Url url;
  if (input.kind() != LoginKind::Sync || !input.derived() || input.secret().size() != 32 || input.user().empty() ||
      input.user().find_first_of("\r\n") != input.user().npos || !posix::Url::parse(input.origin(), url) ||
      url.path != "/")
    return {AuthError::Invalid};
  for (char c : input.secret())
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return {AuthError::Invalid};
  posix::wipe(key_.data(), key_.size());
  origin_ = url.origin;
  user_ = input.user();
  key_ = input.secret();
  return {AuthError::None, 1, 1, 0};
}
bool PosixAdapter::prepare(AccountEntry& input, CredentialCapture& capture) {
  // KOReader password derivation is vendor wire compatibility, never a new
  // password hashing scheme. Only its derived credential enters the vault.
  const size_t n = strlen(input.password.data());
  if (!n) return false;
  std::array<uint8_t, 16> digest{};
  wc_Md5 md5{};
  if (wc_InitMd5(&md5)) return false;
  bool ok = wc_Md5Update(&md5, reinterpret_cast<const uint8_t*>(input.password.data()), n) == 0 &&
            wc_Md5Final(&md5, digest.data()) == 0;
  wc_Md5Free(&md5);
  posix::wipe(input.password.data(), input.password.size());
  std::array<char, 32> key{};
  static constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 16; ++i) {
    key[2 * i] = hex[digest[i] >> 4];
    key[2 * i + 1] = hex[digest[i] & 15];
  }
  posix::wipe(digest.data(), digest.size());
  if (ok) ok = capture.capture(LoginKind::Sync, input.server.data(), input.user.data(), key.data(), key.size(), true);
  posix::wipe(key.data(), key.size());
  return ok;
}
bool PosixAdapter::validate(const CredentialCapture& input) {
  // Validate the candidate on the documented sync route. A denial never probes
  // native/mobile routes and never mutates the current login.
  posix::Url url;
  if (!posix::Url::parse(input.origin(), url) || url.path != "/" ||
      input.user().find_first_of("\r\n") != input.user().npos)
    return false;
  std::string h =
      "x-auth-user: " + std::string(input.user()) + "\r\nx-auth-key: " + std::string(input.secret()) + "\r\n";
  posix::HttpResponse reply;
  bool ok = http_.open(url.origin + "/api/v1/koreader/users/auth", "GET", h, {}, reply, 0) && reply.status == 200;
  posix::wipe(h.data(), h.size());
  // Consume and validate bounded response framing; body is deliberately private.
  size_t bytes = 0;
  char buffer[128];
  while (ok) {
    int n = http_.read(buffer, sizeof(buffer));
    if (n < 0) {
      ok = false;
      break;
    }
    if (!n) break;
    bytes += n;
    if (bytes > 4096) {
      ok = false;
      break;
    }
  }
  ok = ok && http_.finish();
  http_.close();
  return ok;
}
int PosixAdapter::open(std::string_view path) {
  if (key_.empty() || path.empty() || path.front() != '/') return 0;
  std::string h = headers();
  posix::HttpResponse r;
  bool ok = http_.open(origin_ + "/api/v1" + std::string(path), "GET", h, {}, r, 0);
  posix::wipe(h.data(), h.size());
  status_ = ok ? r.status : 0;
  return status_;
}
int PosixAdapter::finish() { return http_.finish() ? status_ : 0; }
bool PosixAdapter::startCatalog(std::string_view device) {
  return !key_.empty() && catalog_.start({device, "original", CatalogFeed::Inventory});
}
bool PosixAdapter::transfer(const CatalogRow& selection, uint8_t choice, int directory, const std::string& leaf,
                            std::atomic<uint64_t>& received) {
  if (choice >= selection.fileCount || !startCatalog("BookSync")) return false;
  bool found = false, complete = false;
  CatalogFile file{};
  while (true) {
    auto step = catalog_.next(scratch_);
    if (step == CatalogStep::End) {
      complete = true;
      break;
    }
    if (step == CatalogStep::Error) break;
    if (scratch_.alias != selection.alias) continue;
    for (unsigned i = 0; i < scratch_.fileCount; ++i) {
      auto& candidate = scratch_.files[i];
      const auto& saved = selection.files[choice];
      if (candidate.alias != saved.alias) continue;
      if (found || candidate.version != saved.version || candidate.digest != saved.digest ||
          candidate.rendition != saved.rendition || candidate.format != saved.format) {
        catalog_.cancel();
        return false;
      }
      found = true;
      file = candidate;
    }
  }
  catalog_.cancel();
  if (!found || !complete || std::strcmp(file.format.data(), "epub") ||
      std::string_view(file.acquisition.data()).substr(0, 8) != "/api/v1/")
    return false;
  std::string h = headers(), etag;
  struct Proof {
    const CatalogFile& file;
  } proof{file};
  const auto verify = [](int fd, void* raw) {
    const auto& f = static_cast<Proof*>(raw)->file;
    struct stat st{};
    if (fstat(fd, &st) || st.st_size <= 0 || (f.sizeKnown && static_cast<uint64_t>(st.st_size) != f.bytes))
      return false;
    // Same reader sampled digest used by the existing Download adapter. It is
    // compatibility evidence; TLS supplies transport authentication.
    if (std::strlen(f.digest.data()) != 32) return false;
    wc_Md5 hash{};
    if (wc_InitMd5(&hash)) return false;
    std::array<uint8_t, 1024> scratch{};
    std::array<uint8_t, 16> digest{};
    bool ok = true;
    for (unsigned i = 0; i < 12 && ok; ++i) {
      uint64_t offset = i ? 1024ull << (2 * (i - 1)) : 0;
      if (offset >= static_cast<uint64_t>(st.st_size)) break;
      size_t n = std::min<uint64_t>(scratch.size(), st.st_size - offset), at = 0;
      while (at < n) {
        auto r = pread(fd, scratch.data() + at, n - at, offset + at);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) {
          ok = false;
          break;
        }
        at += r;
      }
      ok = ok && wc_Md5Update(&hash, scratch.data(), n) == 0;
    }
    ok = ok && wc_Md5Final(&hash, digest.data()) == 0;
    wc_Md5Free(&hash);
    static constexpr char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 16 && ok; ++i)
      ok = f.digest[2 * i] == hex[digest[i] >> 4] && f.digest[2 * i + 1] == hex[digest[i] & 15];
    return ok;
  };
  bool ok =
      posix::download(http_, origin_ + file.acquisition.data(), h, directory, leaf, etag, received, verify, &proof);
  posix::wipe(h.data(), h.size());
  return ok;
}
}  // namespace booksync::server

namespace booksync::posix {
std::unique_ptr<ReaderAdapter> defaultReaderAdapter(const HttpOptions& options, const std::atomic<bool>& cancel) {
  return makeUniqueNoThrow<server::PosixAdapter>(options, cancel);
}
}  // namespace booksync::posix
