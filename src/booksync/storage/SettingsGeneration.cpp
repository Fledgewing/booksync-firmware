// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsGeneration.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
namespace booksync::storage {
namespace {
constexpr PublishPaths Selector{"/.booksync/settings-generation", "/.booksync/settings-generation.tmp",
                                "/.booksync/settings-generation.bak"};
constexpr uint32_t Magic = 0x31534742;
void encode(uint8_t* b, uint32_t epoch) {
  const uint32_t words[] = {Magic, 1, epoch, Magic ^ 1u ^ epoch};
  for (unsigned i = 0; i < 16; ++i) b[i] = words[i / 4] >> ((i % 4) * 8);
}
bool decode(FsFile& file, uint32_t& epoch) {
  uint8_t bytes[16]{};
#if SIZE_MAX < UINT64_MAX
  if (file.fileSize64() != sizeof(bytes)) return false;
#else
  if (file.fileSize() != sizeof(bytes)) return false;
#endif
  if (file.read(bytes, sizeof(bytes)) != sizeof(bytes)) return false;
  uint32_t words[4]{};
  for (unsigned i = 0; i < 16; ++i) words[i / 4] |= uint32_t(bytes[i]) << ((i % 4) * 8);
  epoch = words[2];
  return words[0] == Magic && words[1] == 1 && epoch && words[3] == (Magic ^ 1u ^ epoch);
}
}  // namespace
SettingsGeneration& ownedSettings() {
  static SettingsGeneration value;
  return value;
}
bool SettingsGeneration::validate(FsFile& file, void*) {
  uint32_t epoch = 0;
  return decode(file, epoch);
}
bool SettingsGeneration::select(uint32_t& epoch) {
  if (!Storage.ready()) return false;
  const auto source = FilePublish::select(Selector, validate);
  if (source == PublishedFile::Missing) {
    epoch = 0;
    return true;
  }
  if (source == PublishedFile::Unreadable) return false;
  auto file = Storage.open(source == PublishedFile::Current ? Selector.current : Selector.backup, O_RDONLY);
  const bool ok = file && decode(file, epoch);
  const bool closed = file.close();
  return ok && closed;
}
void SettingsGeneration::format() {
  for (unsigned kind = 0; kind < 2; ++kind) {
    const char* leaf = kind ? "reminders" : "home-layout.json";
    for (unsigned i = 0; i < 3; ++i) {
      const char* suffix = i == 0 ? "" : i == 1 ? ".tmp" : ".bak";
      if (generation_)
        std::snprintf(paths_[kind][i], sizeof(paths_[kind][i]), "/.booksync/settings-%08lx-%s%s",
                      static_cast<unsigned long>(generation_), leaf, suffix);
      else
        std::snprintf(paths_[kind][i], sizeof(paths_[kind][i]), "/.booksync/%s%s", leaf, suffix);
    }
  }
}
bool SettingsGeneration::load() {
  if (loaded_) return Storage.ready();
  if (!select(generation_)) {
    LOG_ERR("BSR", "Settings generation unavailable; bytes preserved");
    return false;
  }
  format();
  loaded_ = true;
  return true;
}
bool SettingsGeneration::paths(SettingsFile kind, PublishPaths& out) {
  if (!load()) return false;
  const auto i = static_cast<unsigned>(kind);
  if (i >= 2) return false;
  out = {paths_[i][0], paths_[i][1], paths_[i][2]};
  return true;
}
bool SettingsGeneration::fresh(uint32_t epoch) {
  char path[64];
  for (unsigned kind = 0; kind < 2; ++kind)
    for (unsigned i = 0; i < 3; ++i) {
      std::snprintf(path, sizeof(path), "/.booksync/settings-%08lx-%s%s", static_cast<unsigned long>(epoch),
                    kind ? "reminders" : "home-layout.json",
                    i == 0   ? ""
                    : i == 1 ? ".tmp"
                             : ".bak");
      if (Storage.exists(path)) return false;
    }
  return true;
}
SettingsResetState SettingsGeneration::reset() {
  if (!load()) return SettingsResetState::Failed;
  if (!publishing_) {
    if (Storage.exists(Selector.current) && !FilePublish::validateCurrent(Selector, validate)) {
      LOG_ERR("BSR", "Damaged settings selector retained; reset refused");
      return SettingsResetState::Failed;
    }
    uint32_t current = 0;
    if (!select(current) || current != generation_) {
      LOG_ERR("BSR", "Settings generation changed; reset refused");
      return SettingsResetState::Failed;
    }
    target_ = generation_;
    unsigned tries = 0;
    do {
      if (target_ == UINT32_MAX || ++tries > 16) {
        LOG_ERR("BSR", "No fresh settings generation");
        return SettingsResetState::Failed;
      }
      ++target_;
    } while (!fresh(target_));
    uint8_t bytes[16];
    encode(bytes, target_);
    FilePublish writer(Selector, validate);
    if (!writer.begin(sizeof(bytes)) || !writer.write(bytes, sizeof(bytes))) {
      LOG_ERR("BSR", "Reset staging failed; previous settings unchanged");
      return SettingsResetState::Failed;
    }
    if (writer.finish()) {
      generation_ = target_;
      format();
      return SettingsResetState::Done;
    }
    // A failed final barrier can leave the new selector visible. Do not expose
    // it or report Failed until its identity/durability has been reconciled.
    publishing_ = true;
  }
  uint32_t selected = 0;
  if (!select(selected)) return SettingsResetState::Pending;
  if (selected == target_) {
    FilePublish writer(Selector, validate);
    if (!writer.confirm()) return SettingsResetState::Pending;
    generation_ = target_;
    format();
    publishing_ = false;
    return SettingsResetState::Done;
  }
  if (selected == generation_) {
    // Backup selection alone cannot disprove a visible new primary after a
    // transient read failure. Positively inspect current before claiming Failed.
    if (Storage.exists(Selector.current)) {
      auto file = Storage.open(Selector.current, O_RDONLY);
      uint32_t current = 0;
      const bool old = file && decode(file, current) && current == generation_;
      const bool closed = file.close();
      if (!old || !closed) return SettingsResetState::Pending;
    }
    if (!FilePublish::syncParent(Selector.current)) return SettingsResetState::Pending;
    publishing_ = false;
    LOG_ERR("BSR", "Reset not published; previous settings unchanged");
    return SettingsResetState::Failed;
  }
  return SettingsResetState::Pending;
}
}  // namespace booksync::storage
