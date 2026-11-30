// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateProof.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
namespace booksync::update {
namespace {
static constexpr storage::PublishPaths paths[2] = {
    {"/.booksync/update.slot0.proof", "/.booksync/update.slot0.proof.tmp", "/.booksync/update.slot0.proof.bak"},
    {"/.booksync/update.slot1.proof", "/.booksync/update.slot1.proof.tmp", "/.booksync/update.slot1.proof.bak"}};
void put32(uint8_t* out, uint32_t value) {
  for (unsigned n = 0; n < 4; ++n) out[n] = uint8_t(value >> (8 * n));
}
uint32_t get32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
void hex(const uint8_t* in, char out[65]) {
  static constexpr char alphabet[] = "0123456789abcdef";
  for (unsigned n = 0; n < 32; ++n) {
    out[n * 2] = alphabet[in[n] >> 4];
    out[n * 2 + 1] = alphabet[in[n] & 15];
  }
  out[64] = 0;
}
}  // namespace
bool makeArtifactProof(const Feed::Release& release, ArtifactProof& out) {
  if (!release.firmwareSigned || !release.firmwareSize || release.firmwareSize > UINT32_MAX ||
      !memchr(release.tagName, 0, sizeof(release.tagName)) ||
      !memchr(release.firmwareUrl, 0, sizeof(release.firmwareUrl)))
    return false;
  const char* slash = strrchr(release.firmwareUrl, '/');
  const char* asset = slash ? slash + 1 : release.firmwareUrl;
  if (!*asset || strlen(asset) >= sizeof(out.asset) ||
      !update_signature::decodeHex(release.firmwareSha256, out.digest, 32))
    return false;
  snprintf(out.tag, sizeof(out.tag), "%s", release.tagName);
  snprintf(out.asset, sizeof(out.asset), "%s", asset);
  memcpy(out.signature, release.firmwareSignature, sizeof(out.signature));
  out.bytes = uint32_t(release.firmwareSize);
  return true;
}
bool verifyArtifactProof(const ArtifactProof& proof, const Device& device, const uint8_t actual[32], size_t size) {
  if (!memchr(proof.tag, 0, sizeof(proof.tag)) || !memchr(proof.asset, 0, sizeof(proof.asset))) return false;
  char digest[65];
  hex(proof.digest, digest);
  return update_signature::checkStaged(device.root, update_signature::kMinSerial, proof.tag, proof.asset, digest,
                                       proof.signature, device.stem, actual, size,
                                       proof.bytes) == update_signature::Result::Ok;
}
bool ProofStore::readProof(FsFile& file) {
  if (file.fileSize() != sizeof(bytes_) || file.read(bytes_, sizeof(bytes_)) != sizeof(bytes_) ||
      memcmp(bytes_, "BSUPR1\r\n", 8) || !memchr(bytes_ + 8, 0, 128) || !memchr(bytes_ + 136, 0, 96) ||
      !get32(bytes_ + 428) || get32(bytes_ + 432) != descriptorCrc(bytes_, 432))
    return false;
  return true;
}
bool ProofStore::validProof(FsFile& file, void* context) { return static_cast<ProofStore*>(context)->readProof(file); }
bool ProofStore::loadProof(uint8_t slot, ArtifactProof& out) {
  if (slot > 1 || !storage::FilePublish::validateCurrent(paths[slot], validProof, this)) return false;
  memcpy(out.tag, bytes_ + 8, 128);
  memcpy(out.asset, bytes_ + 136, 96);
  memcpy(out.digest, bytes_ + 232, 32);
  memcpy(out.signature, bytes_ + 264, 164);
  out.bytes = get32(bytes_ + 428);
  return true;
}
bool ProofStore::saveProof(uint8_t slot, const ArtifactProof& proof) {
  if (slot > 1 || !proof.bytes || !memchr(proof.tag, 0, 128) || !memchr(proof.asset, 0, 96)) return false;
  memset(bytes_, 0, sizeof(bytes_));
  memcpy(bytes_, "BSUPR1\r\n", 8);
  memcpy(bytes_ + 8, proof.tag, 128);
  memcpy(bytes_ + 136, proof.asset, 96);
  memcpy(bytes_ + 232, proof.digest, 32);
  memcpy(bytes_ + 264, proof.signature, 164);
  put32(bytes_ + 428, proof.bytes);
  put32(bytes_ + 432, descriptorCrc(bytes_, 432));
  storage::FilePublish transaction(paths[slot], validProof, this);
  if (!transaction.begin(sizeof(bytes_)) || !transaction.write(bytes_, sizeof(bytes_)) || !transaction.finish()) {
    LOG_ERR("UPDATE", "Cannot commit slot signature proof");
    return false;
  }
  return true;
}
}  // namespace booksync::update
