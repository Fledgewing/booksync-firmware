// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateStage.h"

#include <Logging.h>

#include <cstring>
namespace booksync::update {
namespace {
constexpr storage::PublishPaths paths{"/.booksync/update.selection", "/.booksync/update.selection.tmp",
                                      "/.booksync/update.selection.bak"};
uint32_t get32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
void put32(uint8_t* p, uint32_t n) {
  for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(n >> (i * 8));
}
}  // namespace
bool UpdateStage::valid(FsFile& file, void* p) {
  auto& self = *static_cast<UpdateStage*>(p);
  auto* b = self.bytes_;
  return file.fileSize() == sizeof(self.bytes_) && file.read(b, sizeof(self.bytes_)) == sizeof(self.bytes_) &&
         !memcmp(b, "BUSTG1\r\n", 8) && memchr(b + 8, 0, 128) && memchr(b + 136, 0, 48) && memchr(b + 184, 0, 512) &&
         memchr(b + 696, 0, 65) && get32(b + 925) && b[929] <= 1 && !b[930] && !b[931] &&
         descriptorCrc(b, 932) == get32(b + 932);
}
bool UpdateStage::loadRelease(Feed::Release& out) {
  out = {};
  if (!storage::FilePublish::validateCurrent(paths, valid, this)) return false;
  memcpy(out.tagName, bytes_ + 8, 128);
  memcpy(out.booksyncVersion, bytes_ + 136, 48);
  memcpy(out.firmwareUrl, bytes_ + 184, 512);
  memcpy(out.firmwareSha256, bytes_ + 696, 65);
  memcpy(out.firmwareSignature, bytes_ + 761, 164);
  out.firmwareSize = get32(bytes_ + 925);
  out.prerelease = bytes_[929];
  out.tagFound = out.booksyncVersionFound = out.firmwareFound = out.firmwareSigned = true;
  if (!update_pick::eligible(out, update_pick::Channel::Preview)) {
    out = {};
    return false;
  }
  return true;
}
bool UpdateStage::saveRelease(const Feed::Release& value) {
  if (!value.firmwareSigned || !value.firmwareSize || value.firmwareSize > UINT32_MAX ||
      !memchr(value.tagName, 0, 128) || !memchr(value.booksyncVersion, 0, 48) || !memchr(value.firmwareUrl, 0, 512) ||
      !memchr(value.firmwareSha256, 0, 65) || !update_pick::eligible(value, update_pick::Channel::Preview))
    return false;
  memset(bytes_, 0, sizeof(bytes_));
  memcpy(bytes_, "BUSTG1\r\n", 8);
  memcpy(bytes_ + 8, value.tagName, 128);
  memcpy(bytes_ + 136, value.booksyncVersion, 48);
  memcpy(bytes_ + 184, value.firmwareUrl, 512);
  memcpy(bytes_ + 696, value.firmwareSha256, 65);
  memcpy(bytes_ + 761, value.firmwareSignature, 164);
  put32(bytes_ + 925, uint32_t(value.firmwareSize));
  bytes_[929] = value.prerelease;
  put32(bytes_ + 932, descriptorCrc(bytes_, 932));
  storage::FilePublish publication(paths, valid, this);
  if (!publication.begin(sizeof(bytes_)) || !publication.write(bytes_, sizeof(bytes_)) || !publication.finish()) {
    LOG_ERR("UPDATE", "Cannot retain verified staged selection");
    return false;
  }
  return true;
}
}  // namespace booksync::update
