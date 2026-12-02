// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FilePublish.h"
#include "booksync/interface/SavedChanges.h"
namespace booksync::storage {
// Only Home layout/widget options and reminders belong to this generation.
// Credentials, native preferences, PIN, pairing, imports and queues never do.
enum class SettingsFile : uint8_t { Layout, Reminders };
class SettingsGeneration {
 public:
  bool paths(SettingsFile, PublishPaths&);
  SettingsResetState reset();
  bool publishing() const { return publishing_; }
  uint32_t generation() const { return generation_; }

 private:
  uint32_t generation_ = 0, target_ = 0;
  bool loaded_ = false, publishing_ = false;
  char paths_[2][3][64]{};  // Boot-owned paths, reused; no payload buffers/heap.
  bool load();
  void format();
  bool fresh(uint32_t);
  static bool validate(FsFile&, void*);
  bool select(uint32_t&);
};
static_assert(sizeof(SettingsGeneration) <= 416);
SettingsGeneration& ownedSettings();
}  // namespace booksync::storage
