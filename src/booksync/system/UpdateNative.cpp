// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateNative.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>
namespace booksync::update {
namespace {
const char* stem(Board board) {
  switch (board) {
    case Board::Pro:
      return "firmware-x4-pro";
    case Board::Classic:
      return "firmware-x4-classic";
    case Board::C3:
      return "firmware-x3-x4";
  }
  return "";
}
}  // namespace
NativePort::~NativePort() { unlock(); }
bool NativePort::initialize() {
  if (held_) return false;
  ready_ = selectedReady_ = false;
  if (!memchr(config_.build.product, 0, sizeof(config_.build.product)) ||
      !version::validProduct(config_.build.product) ||
      static_cast<unsigned>(config_.build.board) > static_cast<unsigned>(Board::C3)) {
    LOG_ERR("UPDATE", "Invalid executing-image descriptor");
    return false;
  }
  if (!config_.state || !io_.slots(slots_) || slots_.running > 1 || slots_.capacity < 64 * 1024 ||
      slots_.capacity % 4096 || !hash_.start()) {
    LOG_ERR("UPDATE", "Update slots unavailable");
    return false;
  }
  for (size_t offset = 0; offset < 0xc00; offset += sizeof(scratch_)) {
    if (!io_.readLayout(offset, scratch_, sizeof(scratch_)) || !hash_.append(scratch_, sizeof(scratch_))) {
      LOG_ERR("UPDATE", "Partition identity read failed");
      return false;
    }
  }
  device_.board = config_.build.board;
  device_.stem = stem(device_.board);
  device_.slotBytes = slots_.capacity;
  device_.root = config_.root;
  if (!hash_.finish(device_.layout) || memcmp(device_.layout, config_.build.layout, 32)) {
    LOG_ERR("UPDATE", "Running partition identity differs from build");
    return false;
  }
  ready_ = true;
  return true;
}
Ports NativePort::ports() {
  return {
      this,
      [](void* p) {
        auto& n = *static_cast<NativePort*>(p);
        return n.config_.state ? n.config_.state(n.config_.context) : Context{};
      },
      [](void* p, bool previous, Image& image) { return static_cast<NativePort*>(p)->lock(previous, image); },
      [](void* p) { static_cast<NativePort*>(p)->unlock(); },
      [](void* p, Image& image) { return static_cast<NativePort*>(p)->boot(image); },
      [](void* p, const uint8_t digest[32]) { return static_cast<NativePort*>(p)->compatible(digest); },
      [](void* p, bool previous, const Image& image) { return static_cast<NativePort*>(p)->write(previous, image); },
      [](void* p) { static_cast<NativePort*>(p)->io_.restartUpdate(); }};
}
void NativePort::selectRelease(const Feed::Release& release) {
  if (held_) return;
  selectedReady_ = memchr(release.booksyncVersion, 0, sizeof(release.booksyncVersion)) &&
                   version::validProduct(release.booksyncVersion) && makeArtifactProof(release, selected_);
  if (selectedReady_) memcpy(selectedProduct_, release.booksyncVersion, sizeof(selectedProduct_));
}
bool NativePort::readFile(void* p, size_t offset, uint8_t* bytes, size_t length) {
  auto& n = *static_cast<NativePort*>(p);
  const bool ok = n.file_ && n.file_.seekSet(offset) && n.file_.read(bytes, length) == static_cast<int>(length);
  if (ok && (offset % 4096) + length >= 4096) n.io_.cooperate();
  return ok;
}
bool NativePort::readFlash(void* p, size_t offset, uint8_t* bytes, size_t length) {
  auto& n = *static_cast<NativePort*>(p);
  const bool ok = n.io_.readSlot(n.readingSlot_, offset, bytes, length);
  if (ok && (offset % 4096) + length >= 4096) n.io_.cooperate();
  return ok;
}
ImageRead NativePort::slotReader(uint8_t slot) {
  readingSlot_ = slot;
  return {this, slots_.capacity, 0, readFlash};
}
bool NativePort::inspectSlot(uint8_t slot, InspectedImage& out) {
  return inspector_.inspect(slotReader(slot), slots_.chip, out) == ImageCheck::Ok;
}
void NativePort::imageValue(const InspectedImage& from, Image& out, bool trusted) {
  out.board = from.descriptor.board;
  memcpy(out.layout, from.descriptor.layout, 32);
  memcpy(out.digest, from.digest, 32);
  out.size = from.bytes;
  out.complete = from.bytes != 0;
  out.verified = trusted;
}
bool NativePort::lock(bool previous, Image& out) {
  if (!ready_ || held_) return false;
  held_ = true;
  previous_ = previous;
  written_ = 0;
  if (previous) {
    if (!inspectSlot(uint8_t(1 - slots_.running), locked_)) {
      unlock();
      return false;
    }
    // The newer running image's signed return attestation, not a filename or
    // prior boot alone, authenticates these exact inactive bytes.
    imageValue(locked_, out, compatible(locked_.digest));
    return true;
  }
  file_ = Storage.open("/.booksync/update.image", O_RDONLY);
  if (!file_) {
    LOG_ERR("UPDATE", "Staged image unavailable");
    unlock();
    return false;
  }
  const auto check = inspector_.inspect({this, slots_.capacity, file_.fileSize(), readFile}, slots_.chip, locked_);
  // Logical namespace exclusion remains held while receipt/proof publication
  // needs its own reader. Reopen and validate the final handle again before any
  // erase; that same revalidated handle supplies every flashed byte.
  if (!file_.close()) {
    LOG_ERR("UPDATE", "Staged reader close failed");
    unlock();
    return false;
  }
  if (check != ImageCheck::Ok) {
    out = {};
    out.board = device_.board;
    if (check == ImageCheck::Chip) out.board = device_.board == Board::C3 ? Board::Pro : Board::C3;
    // Metadata absence maps to a layout rejection; incomplete/corrupt streams
    // remain incomplete. No bytes may be written on either result.
    if (check == ImageCheck::Metadata) out.complete = true;
    return true;
  }
  if (!selectedReady_ || strcmp(locked_.descriptor.product, selectedProduct_)) {
    out = {};
    out.board = device_.board;
    memcpy(out.layout, device_.layout, 32);
    return true;
  }
  imageValue(locked_, out, false);
  return true;
}
void NativePort::unlock() {
  if (file_) file_.close();
  held_ = previous_ = false;
}
bool NativePort::boot(Image& out) {
  if (!ready_ || !inspectSlot(slots_.running, boot_)) return false;
  // Starting-state proof: actual executed slot, complete image, exact compiled
  // descriptor and layout. It grants no return permission; that separately needs
  // a current root-verified artifact proof and explicit compatibility attestation.
  if (memcmp(boot_.descriptor.layout, config_.build.layout, 32) ||
      memcmp(boot_.descriptor.dataCode, config_.build.dataCode, 32) ||
      memcmp(boot_.descriptor.returnDigest, config_.build.returnDigest, 32) ||
      strcmp(boot_.descriptor.product, config_.build.product) || boot_.descriptor.board != config_.build.board)
    return false;
  imageValue(boot_, out, true);
  return true;
}
bool NativePort::compatible(const uint8_t digest[32]) {
  if (!ready_ || !previous_ || memcmp(digest, locked_.digest, 32)) return false;
  Image current;
  return boot(current) && proofs_.loadProof(slots_.running, bootProof_) &&
         verifyArtifactProof(bootProof_, device_, boot_.digest, boot_.bytes) &&
         permitsReturn(boot_.descriptor, locked_.descriptor, digest);
}
bool NativePort::write(bool previous, const Image& image) {
  if (!ready_ || !held_ || previous != previous_ || image.size != locked_.bytes ||
      memcmp(image.digest, locked_.digest, 32))
    return false;
  if (config_.attempt) config_.attempt(config_.context);
  if (previous) {
    if (!compatible(image.digest) || !inspectSlot(uint8_t(1 - slots_.running), boot_) || boot_.bytes != image.size ||
        memcmp(boot_.digest, image.digest, 32))
      return false;
    return io_.selectInactive();
  }
  if (!selectedReady_ || !verifyArtifactProof(selected_, device_, image.digest, image.size) ||
      !proofs_.saveProof(uint8_t(1 - slots_.running), selected_))
    return false;
  file_ = Storage.open("/.booksync/update.image", O_RDONLY);
  if (!file_ ||
      inspector_.inspect({this, slots_.capacity, file_.fileSize(), readFile}, slots_.chip, boot_) != ImageCheck::Ok ||
      boot_.bytes != image.size || memcmp(boot_.digest, image.digest, 32)) {
    LOG_ERR("UPDATE", "Staged bytes changed before erase");
    file_.close();
    return false;
  }
  size_t offset = 0;
  while (offset < image.size) {
    if (offset % 4096 == 0 && !io_.eraseInactive(offset, 4096)) {
      LOG_ERR("UPDATE", "Inactive erase failed");
      return false;
    }
    const size_t length = std::min(sizeof(scratch_), image.size - offset);
    if (!readFile(this, offset, scratch_, length) || !io_.writeInactive(offset, scratch_, length)) {
      LOG_ERR("UPDATE", "Inactive write failed");
      return false;
    }
    offset += length;
    written_ = offset;
    if (offset % 4096 == 0) io_.cooperate();
  }
  // Strong readback happens before boot selection. An SDK write return alone is
  // never reported as a verified installation.
  if (!inspectSlot(uint8_t(1 - slots_.running), boot_) || boot_.bytes != image.size ||
      memcmp(boot_.digest, image.digest, 32)) {
    LOG_ERR("UPDATE", "Inactive readback differs from verified image");
    return false;
  }
  if (!file_.close()) {
    LOG_ERR("UPDATE", "Staged reader close failed");
    return false;
  }
  return io_.selectInactive();
}
}  // namespace booksync::update

// Service-only integration root: measured in firmware before runtime admission.
// Never invoked by an activity or boot path.
extern "C" __attribute__((used, retain)) booksync::update::Ports booksync_update_native_link(
    booksync::update::NativePort& port, const booksync::Feed::Release& release) {
  (void)deviceUpdateIo();
  port.initialize();
  port.selectRelease(release);
  return port.ports();
}
