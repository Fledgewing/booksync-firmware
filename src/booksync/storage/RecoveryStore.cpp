// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecoveryStore.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
namespace booksync::storage {
namespace {
constexpr PublishPaths paths{"/.booksync/recovery.v2", "/.booksync/recovery.v2.tmp", "/.booksync/recovery.v2.bak"};
constexpr PublishPaths exported{"/BookSync/recovery/reports.txt", "/BookSync/recovery/reports.txt.tmp",
                                "/BookSync/recovery/reports.txt.bak"};
constexpr char heading[] = "BookSync recovery format 2\nLocal only; sign-in secrets excluded\n";
uint32_t get32(const uint8_t* p) {
  uint32_t n = 0;
  for (unsigned i = 0; i < 4; ++i) n |= uint32_t(p[i]) << (8 * i);
  return n;
}
void put32(uint8_t* p, uint32_t n) {
  for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(n >> (8 * i));
}
uint32_t sum(const uint8_t* p) {
  uint32_t n = 2166136261u;
  for (unsigned i = 0; i < 92; ++i) n = (n ^ p[i]) * 16777619u;
  return n;
}
bool removeIfPresent(const char* path) { return !Storage.exists(path) || Storage.remove(path); }
int formatRecoveryLine(char* out, size_t size, const RestartReport& report) {
  return std::snprintf(out, size, "Report %lu; boot %lu; reset category %u\n", static_cast<unsigned long>(report.id),
                       static_cast<unsigned long>(report.boot), unsigned(report.reason & 31));
}
int formatSoftwareLine(char* out, size_t size, const RestartReport& report) {
  const char* profile = (report.reason >> 5) == 1 ? "C3" : (report.reason >> 5) == 2 ? "S3" : "unknown";
  if (!report.source) return std::snprintf(out, size, "Firmware identity unavailable; profile %s\n", profile);
  return std::snprintf(out, size, "Firmware %u.%u.%u; source %08lx; profile %s\n", report.major, report.minor,
                       report.patch, static_cast<unsigned long>(report.source), profile);
}
}  // namespace
bool RecoveryStore::valid(FsFile& file, void* context) {
  uint8_t bytes[96];
  if (file.fileSize() != sizeof(bytes) || file.read(bytes, sizeof(bytes)) != sizeof(bytes) ||
      std::memcmp(bytes, "BSR2", 4) || get32(bytes + 92) != sum(bytes) || bytes[8] > 1 || bytes[9] > 1 ||
      !get32(bytes + 4))
    return false;
  RecoveryLedger* out = static_cast<RecoveryLedger*>(context);
  if (out) {
    *out = {};
    out->nextId = get32(bytes + 4);
    out->welcomed = bytes[8];
    out->newsSeen = bytes[9];
  }
  uint32_t previous = get32(bytes + 4);
  for (unsigned i = 0; i < 5; ++i) {
    const auto* p = bytes + 12 + i * 16;
    const uint32_t id = get32(p), boot = get32(p + 4);
    if ((p[8] >> 5) > 2 || (id && (!boot || id >= previous)) ||
        (!id && (boot || p[8] || p[9] || p[10] || p[11] || get32(p + 12))))
      return false;
    if (id)
      previous = id;
    else
      previous = 0;
    if (out) out->reports[i] = {id, boot, p[8], p[9], p[10], p[11], get32(p + 12)};
  }
  return !bytes[10] && !bytes[11];
}
bool RecoveryStore::load(RecoveryLedger& out) {
  out = {};
  if (!Storage.ready()) return false;
  if (!Storage.exists(paths.current)) {
    // A torn first publication or damaged/deleted current is not a fresh install.
    if (Storage.exists(paths.staging) || Storage.exists(paths.backup) || Storage.exists("/.booksync/recovery.v1") ||
        Storage.exists("/.booksync/recovery.v1.tmp") || Storage.exists("/.booksync/recovery.v1.bak"))
      return false;
  } else if (!FilePublish::validateCurrent(paths, valid, &out))
    return false;
  // Reconcile a cut after ledger publication but before stale-export cleanup.
  // Never restore exported backup/staging data over the current allowlist.
  bool changed = false;
  if (Storage.exists(exported.current) && !FilePublish::validateCurrent(exported, validExport, &out)) {
    if (!Storage.remove(exported.current)) return false;
    changed = true;
  }
  for (const char* reserved : {exported.staging, exported.backup}) {
    if (Storage.exists(reserved)) {
      if (!Storage.remove(reserved)) return false;
      changed = true;
    }
  }
  return !changed || FilePublish::syncParent(exported.current);
}
bool RecoveryStore::save(const RecoveryLedger& value) {
  RecoveryLedger prior;
  if (!load(prior)) {
    LOG_ERR("BSR", "Cannot replace unreadable recovery ledger");
    return false;
  }
  bool reportsChanged = false;
  for (unsigned i = 0; i < 5; ++i) {
    if (prior.reports[i].id != value.reports[i].id || prior.reports[i].boot != value.reports[i].boot ||
        prior.reports[i].reason != value.reports[i].reason || prior.reports[i].source != value.reports[i].source ||
        prior.reports[i].major != value.reports[i].major || prior.reports[i].minor != value.reports[i].minor ||
        prior.reports[i].patch != value.reports[i].patch)
      reportsChanged = true;
  }
  if (!Storage.ensureDirectoryExists("/.booksync")) {
    LOG_ERR("BSR", "Cannot create recovery directory");
    return false;
  }
  std::memset(bytes_, 0, sizeof(bytes_));
  std::memcpy(bytes_, "BSR2", 4);
  put32(bytes_ + 4, value.nextId);
  bytes_[8] = value.welcomed;
  bytes_[9] = value.newsSeen;
  for (unsigned i = 0; i < 5; ++i) {
    auto* p = bytes_ + 12 + i * 16;
    put32(p, value.reports[i].id);
    put32(p + 4, value.reports[i].boot);
    p[8] = value.reports[i].reason;
    p[9] = value.reports[i].major;
    p[10] = value.reports[i].minor;
    p[11] = value.reports[i].patch;
    put32(p + 12, value.reports[i].source);
  }
  put32(bytes_ + 92, sum(bytes_));
  FilePublish tx(paths, valid);
  if (!tx.begin(sizeof(bytes_)) || !tx.write(bytes_, sizeof(bytes_)) || (!tx.finish() && !tx.confirm())) return false;
  // A report removed/evicted from the ledger must not remain in a stale export.
  // These are our three reserved export paths only; never touch books or logs.
  const bool hadExport = reportsChanged && (Storage.exists(exported.current) || Storage.exists(exported.staging) ||
                                            Storage.exists(exported.backup));
  if ((reportsChanged && (!removeIfPresent(exported.current) || !removeIfPresent(exported.staging) ||
                          !removeIfPresent(exported.backup))) ||
      !removeIfPresent(paths.backup) || (hadExport && !FilePublish::syncParent(exported.current)) ||
      !FilePublish::syncParent(paths.current)) {
    LOG_ERR("BSR", "Recovery cleanup incomplete");
    return false;
  }
  return true;
}
bool RecoveryStore::validExport(FsFile& file, void* context) {
  const auto* ledger = static_cast<const RecoveryLedger*>(context);
  if (!ledger) return false;
  char text[96], actual[96];
  if (file.read(actual, sizeof(heading) - 1) != sizeof(heading) - 1 ||
      std::memcmp(actual, heading, sizeof(heading) - 1))
    return false;
  size_t total = sizeof(heading) - 1;
  for (const auto& report : ledger->reports)
    if (report.id) {
      const int size = formatRecoveryLine(text, sizeof(text), report);
      if (size <= 0 || size >= int(sizeof(text)) || file.read(actual, size) != size || std::memcmp(text, actual, size))
        return false;
      total += size;
      const int softwareSize = formatSoftwareLine(text, sizeof(text), report);
      if (softwareSize <= 0 || softwareSize >= int(sizeof(text)) || file.read(actual, softwareSize) != softwareSize ||
          std::memcmp(text, actual, softwareSize))
        return false;
      total += softwareSize;
    }
  return file.fileSize() == total;
}
bool RecoveryStore::exportReports(const RecoveryLedger& value) {
  if (!Storage.ensureDirectoryExists("/BookSync/recovery")) {
    LOG_ERR("BSR", "Cannot create recovery export directory");
    return false;
  }
  char text[96];
  size_t total = sizeof(heading) - 1;
  for (const auto& report : value.reports)
    if (report.id)
      total += formatRecoveryLine(text, sizeof(text), report) + formatSoftwareLine(text, sizeof(text), report);
  FilePublish tx(exported, validExport, const_cast<RecoveryLedger*>(&value));
  if (!tx.begin(total) || !tx.write(heading, sizeof(heading) - 1)) return false;
  for (const auto& report : value.reports)
    if (report.id) {
      const int size = formatRecoveryLine(text, sizeof(text), report);
      if (!tx.write(text, size)) return false;
      const int softwareSize = formatSoftwareLine(text, sizeof(text), report);
      if (!tx.write(text, softwareSize)) return false;
    }
  return (tx.finish() || tx.confirm()) && removeIfPresent(exported.backup) && FilePublish::syncParent(exported.current);
}
}  // namespace booksync::storage
