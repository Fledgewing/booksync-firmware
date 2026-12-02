// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../../lib/hal/HalUpdateIo.h"
#include "UpdateImage.h"
#include "UpdateProof.h"
namespace booksync::update {
struct NativeConfig {
  Descriptor build;
  const char* root = update_signature::kRootHex;
  void* context = nullptr;
  Context (*state)(void*) = nullptr;
  void (*attempt)(void*) = nullptr;
};
// Owns one frozen staged file or inactive-slot image. No networking or UI here.
// Network producer must be joined before F32 calls this serial owner.
class NativePort final {
 public:
  NativePort(HalUpdateIo& io, const NativeConfig& config) : io_(io), config_(config) {}
  ~NativePort();
  __attribute__((used, noinline)) bool initialize();
  const Device& device() const { return device_; }
  Ports ports();
  void selectRelease(const Feed::Release&);
  void progress(size_t& done, size_t& total) const {
    done = written_;
    total = locked_.bytes;
  }

 private:
  bool lock(bool previous, Image&);
  void unlock();
  bool boot(Image&);
  bool compatible(const uint8_t digest[32]);
  __attribute__((used, noinline)) bool write(bool previous, const Image&);
  ImageRead slotReader(uint8_t);
  bool inspectSlot(uint8_t, InspectedImage&);
  void imageValue(const InspectedImage&, Image&, bool trusted);
  static bool readFile(void*, size_t, uint8_t*, size_t);
  static bool readFlash(void*, size_t, uint8_t*, size_t);
  HalUpdateIo& io_;
  NativeConfig config_;
  HalUpdateSlots slots_{};
  Device device_{Board::C3, {}, "", 0};
  ImageInspector inspector_;
  UpdateHash hash_;
  InspectedImage locked_{}, boot_{};
  ArtifactProof selected_{}, bootProof_{};
  ProofStore proofs_;
  FsFile file_;
  uint8_t scratch_[256]{};
  char selectedProduct_[48]{};
  uint8_t readingSlot_ = 0;
  size_t written_ = 0;
  bool ready_ = false, held_ = false, previous_ = false, selectedReady_ = false;
};
static_assert(sizeof(NativePort) <= 4096);
}  // namespace booksync::update
