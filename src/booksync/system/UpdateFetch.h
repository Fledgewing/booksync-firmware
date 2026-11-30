// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "UpdateFlow.h"
#include "UpdateImage.h"
#include "UpdateProof.h"
#include "UpdateStage.h"

namespace booksync::update {
// Worker-only synchronous transport. An opened response is complete/framed;
// finish must prove all bytes consumed. No UI, account or TLS handle escapes.
struct FetchIo {
  void* context;
  int (*open)(void*, const char* url, const char* spool, size_t maximum, bool firmware);
  int (*read)(void*, char*, size_t);
  int (*finish)(void*);
  void (*close)(void*);
  bool (*permitted)(void*);
  uint64_t (*freeBytes)(void*);
};
struct FetchConfig {
  Device device;
  update_pick::Channel channel = update_pick::Channel::Preview;
  const char* feed = "https://raw.githubusercontent.com/Fledgewing/BookSync/xteink-feed/xteink/releases.json";
};
// Fallibly owned session workspace: the SAX decoder and selection cannot live
// on the C3 worker stack. Reuse for every request; no per-chunk allocations.
class UpdateFetch final {
 public:
  UpdateFetch(FetchConfig, FetchIo);
  ~UpdateFetch() { io_.close(io_.context); }
  Transfer check(Feed::Release& out);
  Transfer download(const Feed::Release&);
  bool spaceFor(size_t bytes) {
    return bytes && bytes <= config_.device.slotBytes && io_.freeBytes(io_.context) >= uint64_t(bytes) + 64 * 1024;
  }
  bool stored(Feed::Release& out) { return stage_.loadRelease(out); }

 private:
  bool permitted() const { return io_.permitted(io_.context); }
  bool consume(size_t maximum, bool feed);
  bool validateArtifact(FsFile&);
  static bool artifactValidator(FsFile&, void*);
  static void visit(void*, const Feed::Release&);
  FetchConfig config_;
  FetchIo io_;
  Feed parser_;
  Feed::Release selected_{};
  ArtifactProof proof_{};
  UpdateStage stage_;
  UpdateHash hash_;
  uint8_t bytes_[256]{}, signature_[164]{}, root_[32]{}, digest_[32]{};
  char signatureText_[512]{}, signatureUrl_[600]{}, digestHex_[65]{};
  size_t received_ = 0;
};
static_assert(sizeof(UpdateFetch) <= 10 * 1024, "Bound the shared SAX/selection/signature workspace on C3");
}  // namespace booksync::update
