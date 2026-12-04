// SPDX-License-Identifier: GPL-3.0-or-later
#include "ServiceChoice.h"

#include <Logging.h>

#include <cstring>
namespace booksync::storage {
namespace {
uint32_t checksum(const uint8_t* bytes) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < 12; ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}
uint32_t get(const uint8_t* p) {
  uint32_t n = 0;
  for (unsigned i = 0; i < 4; ++i) n |= uint32_t(p[i]) << (8 * i);
  return n;
}
}  // namespace
bool NativeServiceChoice::validate(FsFile& file, void*) {
  uint8_t bytes[16];
  return file.fileSize() == sizeof(bytes) && file.read(bytes, sizeof(bytes)) == sizeof(bytes) &&
         !std::memcmp(bytes, "BSV1\1\0\0\0", 8) && !bytes[10] && !bytes[11] && get(bytes + 12) == checksum(bytes);
}
bool NativeServiceChoice::load(uint16_t& out) {
  out = 0;
  const auto selected = FilePublish::select(paths_, validate);
  if (selected == PublishedFile::Unreadable || (Storage.exists(paths_.current) && selected != PublishedFile::Current)) {
    LOG_ERR("BSSC", "Saved service choice unavailable; retained");
    return false;
  }
  if (selected == PublishedFile::Missing) return true;
  auto file = Storage.open(selected == PublishedFile::Current ? paths_.current : paths_.backup, O_RDONLY);
  uint8_t bytes[16];
  const bool read = file && file.read(bytes, sizeof(bytes)) == sizeof(bytes);
  const bool closed = file.close();
  if (!read || !closed) {
    LOG_ERR("BSSC", "Saved service choice read failed");
    return false;
  }
  out = uint16_t(bytes[8]) | uint16_t(bytes[9]) << 8;
  return true;
}
bool NativeServiceChoice::seedIfMissing(uint16_t selected) {
  // A saved local-only choice, damaged record or interrupted publication is
  // user-owned state. Upgrade defaults may only fill a genuinely absent store.
  if (Storage.exists(paths_.current) || Storage.exists(paths_.staging) || Storage.exists(paths_.backup)) return true;
  return save(selected);
}
bool NativeServiceChoice::save(uint16_t selected) {
  uint16_t prior;
  if (!load(prior)) return false;
  uint8_t bytes[16]{};
  std::memcpy(bytes, "BSV1\1", 5);
  bytes[8] = uint8_t(selected);
  bytes[9] = uint8_t(selected >> 8);
  const auto hash = checksum(bytes);
  for (unsigned i = 0; i < 4; ++i) bytes[12 + i] = uint8_t(hash >> (8 * i));
  FilePublish writer(paths_, validate);
  if (!writer.begin(sizeof(bytes)) || !writer.write(bytes, sizeof(bytes)) || (!writer.finish() && !writer.confirm())) {
    LOG_ERR("BSSC", "Saved service choice publication incomplete");
    return false;
  }
  return true;
}
}  // namespace booksync::storage
