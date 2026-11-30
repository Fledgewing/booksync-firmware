// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "UpdateDescriptor.h"
#include "booksync/storage/FilePublish.h"
namespace booksync::update {
struct ArtifactProof {
  char tag[128]{};
  char asset[96]{};
  uint8_t digest[32]{};
  uint8_t signature[update_signature::kSignatureBytes]{};
  uint32_t bytes = 0;
};
bool makeArtifactProof(const Feed::Release&, ArtifactProof&);
bool verifyArtifactProof(const ArtifactProof&, const Device&, const uint8_t actualDigest[32], size_t actualBytes);
// Public signatures only, never URLs/credentials. CRC frames the local record;
// reads must still verify signature against actual locked image bytes.
class ProofStore final {
 public:
  bool saveProof(uint8_t slot, const ArtifactProof&);
  __attribute__((used, noinline)) bool loadProof(uint8_t slot, ArtifactProof&);

 private:
  static bool validProof(FsFile&, void*);
  bool readProof(FsFile&);
  uint8_t bytes_[436]{};  // Reused session workspace, not a task-stack record.
};
}  // namespace booksync::update
