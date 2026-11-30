// SPDX-License-Identifier: GPL-3.0-or-later
#include "SavedChangesScan.h"
#include <Logging.h>
#include <cstdio>
#include <cstring>
namespace booksync::storage {
bool SavedChangesScan::journal(SavedChangesSummary& out, bool outgoing) {
  for (unsigned i = 1; i < 3; ++i) {
    const auto n = std::snprintf(names_[i].data(), names_[i].size(), "%s%s", names_[0].data(), i == 1 ? ".tmp" : ".bak");
    if (n < 0 || size_t(n) >= names_[i].size()) return false;
  }
  LifecycleJournal journal({names_[0].data(), names_[1].data(), names_[2].data()});
  JournalUsage usage;
  if (journal.usage(usage) != JournalResult::Ok) return false;
  out.add(usage, outgoing);
  return out.valid;
}
bool SavedChangesScan::inspect(SavedChangesSummary& out) {
  out = {};
  if (!Storage.ready()) return false;
  // Native producer pressure matters even though its source history must not
  // be counted as outgoing work a second time after promotion/archival.
  std::snprintf(names_[0].data(), names_[0].size(), "/.booksync/reader.journal");
  if (!journal(out, false)) return false;
  if (!Storage.exists("/.booksync")) return true;
  auto directory = Storage.open("/.booksync", O_RDONLY);
  if (!directory || !directory.isDirectory()) { directory.close(); return false; }
  auto position = directory.directoryPosition();
  if (!directory.close()) return false;
  // Bounded directory walk, fail closed rather than publish partial counts.
  // No payload, account identifiers or paths are copied into the public view.
  for (unsigned visited = 0; visited < 4096; ++visited) {
    directory = Storage.open("/.booksync", O_RDONLY);
    if (!directory || !directory.seekDirectoryPosition(position)) { directory.close(); return false; }
    auto entry = directory.openNextFile();
    position = directory.directoryPosition();
    if (!entry) {
      const bool ok = !directory.iterationFailed() && !directory.allocationFailed();
      return directory.close() && ok;
    }
    char name[96]{};
    const bool file = !entry.isDirectory();
    const auto length = entry.getName(name, sizeof(name));
    const bool closed = entry.close();
    const bool dirClosed = directory.close();
    if (!closed || !dirClosed || length >= sizeof(name) - 1) return false;
    const std::string_view filename{name};
    if (!file || filename.substr(0, 6) != "queue-") continue;
    constexpr std::string_view ending = ".journal", backup = ".journal.bak";
    bool isBackup = filename.size() >= backup.size() && filename.substr(filename.size() - backup.size()) == backup;
    if (!isBackup && (filename.size() < ending.size() || filename.substr(filename.size() - ending.size()) != ending)) continue;
    const auto n = std::snprintf(names_[0].data(), names_[0].size(), "/.booksync/%.*s", int(filename.size() - (isBackup ? 4 : 0)), name);
    if (n < 0 || size_t(n) >= names_[0].size()) return false;
    if (isBackup && Storage.exists(names_[0].data())) continue;
    if (!journal(out, true)) return false;
  }
  LOG_ERR("BSQ", "Saved change directory exceeds inspection bound");
  return false;
}
}  // namespace booksync::storage
