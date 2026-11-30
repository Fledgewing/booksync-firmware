// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateFetch.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
namespace booksync::update {
namespace {
bool pro(const char* n) { return update_pick::matchesAsset(n, "firmware-x4-pro"); }
bool classic(const char* n) { return update_pick::matchesAsset(n, "firmware-x4-classic"); }
bool c3(const char* n) { return update_pick::matchesAsset(n, "firmware-x3-x4"); }
constexpr storage::PublishPaths imagePaths{"/.booksync/update.image", "/.booksync/update.image.tmp",
                                           "/.booksync/update.image.bak"};
constexpr const char* responsePath = "/.booksync/update.response";
bool secureUrl(const char* url, size_t capacity) {
  if (!url || capacity < 9) return false;
  size_t length = 0;
  while (length < capacity && url[length]) ++length;
  if (length == capacity || length < 9 || strncmp(url, "https://", 8)) return false;
  const char* end = strchr(url + 8, '/');
  if (!end || end == url + 8) return false;
  for (const char* p = url + 8; *p; ++p)
    if (static_cast<unsigned char>(*p) <= 32 || *p == '@' || *p == '#' || *p == '\\') return false;
  return true;
}
void hex(const uint8_t* bytes, char* out) {
  static constexpr char digits[] = "0123456789abcdef";
  for (unsigned n = 0; n < 32; ++n) {
    out[n * 2] = digits[bytes[n] >> 4];
    out[n * 2 + 1] = digits[bytes[n] & 15];
  }
  out[64] = 0;
}
}  // namespace
UpdateFetch::UpdateFetch(FetchConfig config, FetchIo io)
    : config_(config),
      io_(io),
      parser_(config.device.board == Board::Pro       ? pro
              : config.device.board == Board::Classic ? classic
                                                      : c3,
              visit, this) {}
void UpdateFetch::visit(void* p, const Feed::Release& release) {
  auto& self = *static_cast<UpdateFetch*>(p);
  update_pick::keep(self.selected_, release, self.config_.channel);
}
bool UpdateFetch::consume(size_t maximum, bool feed) {
  received_ = 0;
  if (!hash_.start()) return false;
  while (permitted()) {
    const int n = io_.read(io_.context, reinterpret_cast<char*>(bytes_), sizeof(bytes_));
    if (n < 0 || size_t(n) > sizeof(bytes_) || size_t(n) > maximum - received_) return false;
    if (!n) return io_.finish(io_.context) == 200 && hash_.finish(digest_);
    if (!hash_.append(bytes_, size_t(n))) return false;
    if (feed) parser_.feed(reinterpret_cast<const char*>(bytes_), size_t(n));
    received_ += size_t(n);
  }
  return false;
}
Transfer UpdateFetch::check(Feed::Release& out) {
  out = {};
  selected_ = {};
  parser_.reset();
  if (!update_signature::decodeHex(config_.device.root, root_, sizeof(root_))) return Transfer::Root;
  if (!permitted()) return Transfer::Cancelled;
  if (!secureUrl(config_.feed, sizeof(signatureUrl_) - 4)) return Transfer::Network;
  const int length = snprintf(signatureUrl_, sizeof(signatureUrl_), "%s.sig", config_.feed);
  if (length < 0 || size_t(length) >= sizeof(signatureUrl_)) return Transfer::Network;
  if (io_.open(io_.context, signatureUrl_, responsePath, sizeof(signatureText_), false) != 200) {
    io_.close(io_.context);
    return permitted() ? Transfer::Network : Transfer::Cancelled;
  }
  size_t used = 0;
  bool complete = false;
  while (permitted()) {
    const int n = io_.read(io_.context, reinterpret_cast<char*>(bytes_), sizeof(bytes_));
    if (n < 0 || size_t(n) > sizeof(bytes_) || size_t(n) > sizeof(signatureText_) - used) break;
    if (!n) {
      complete = io_.finish(io_.context) == 200;
      break;
    }
    memcpy(signatureText_ + used, bytes_, size_t(n));
    used += size_t(n);
  }
  io_.close(io_.context);
  if (!permitted()) return Transfer::Cancelled;
  if (!complete) return Transfer::Network;
  if (!update_signature::decodeDetached(signatureText_, used, "releases.json", signature_)) return Transfer::Signature;
  if (io_.open(io_.context, config_.feed, responsePath, 256 * 1024, false) != 200) {
    io_.close(io_.context);
    return permitted() ? Transfer::Network : Transfer::Cancelled;
  }
  complete = consume(256 * 1024, true);
  io_.close(io_.context);
  if (!permitted()) return Transfer::Cancelled;
  if (!complete) return Transfer::Network;
  hex(digest_, digestHex_);
  if (!parser_.complete() || update_signature::checkFeed(signature_, {root_, update_signature::kMinSerial},
                                                         digestHex_) != update_signature::Result::Ok)
    return Transfer::Signature;
  // This is the sole publication point. Until complete signed-feed verification,
  // visitors and stale selections are private, provisional values.
  out = selected_;
  return Transfer::VerifiedFeed;
}
bool UpdateFetch::artifactValidator(FsFile& file, void* p) {
  return static_cast<UpdateFetch*>(p)->validateArtifact(file);
}
bool UpdateFetch::validateArtifact(FsFile& file) {
  if (!permitted() || file.fileSize() != proof_.bytes || !hash_.start()) return false;
  size_t remaining = proof_.bytes;
  while (remaining && permitted()) {
    const size_t n = remaining < sizeof(bytes_) ? remaining : sizeof(bytes_);
    if (file.read(bytes_, n) != int(n) || !hash_.append(bytes_, n)) return false;
    remaining -= n;
  }
  return !remaining && permitted() && hash_.finish(digest_) &&
         verifyArtifactProof(proof_, config_.device, digest_, proof_.bytes);
}
Transfer UpdateFetch::download(const Feed::Release& release) {
  if (!update_signature::decodeHex(config_.device.root, root_, sizeof(root_))) return Transfer::Root;
  if (!permitted()) return Transfer::Cancelled;
  if (!secureUrl(release.firmwareUrl, sizeof(release.firmwareUrl)) || !makeArtifactProof(release, proof_))
    return Transfer::Signature;
  if (!proof_.bytes || proof_.bytes > config_.device.slotBytes) return Transfer::Layout;
  // Keep existing current/backup images and receipts intact. Reserve room for
  // the entire new temporary plus directory/proof/receipt transactions.
  if (io_.freeBytes(io_.context) < uint64_t(proof_.bytes) + 64 * 1024) return Transfer::Space;
  if (io_.open(io_.context, release.firmwareUrl, imagePaths.staging, proof_.bytes, true) != 200) {
    io_.close(io_.context);
    return permitted() ? Transfer::Network : Transfer::Cancelled;
  }
  const bool complete = consume(proof_.bytes, false);
  io_.close(io_.context);
  if (!permitted()) return Transfer::Cancelled;
  if (!complete || received_ != proof_.bytes) return Transfer::Network;
  if (!verifyArtifactProof(proof_, config_.device, digest_, received_)) return Transfer::Signature;
  storage::FilePublish publication(imagePaths, artifactValidator, this);
  if (!publication.resume(proof_.bytes, received_) || !publication.finish()) {
    LOG_ERR("UPDATE", "Verified download publication failed");
    return Transfer::Space;
  }
  if (!stage_.saveRelease(release)) return Transfer::Space;
  return Transfer::Downloaded;
}
}  // namespace booksync::update
