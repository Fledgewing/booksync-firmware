// SPDX-License-Identifier: GPL-3.0-or-later
#include "DeltaRefresh.h"

#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>
namespace booksync::server {
namespace {
uint64_t alias(const char* text) {
  uint64_t n = 0;
  if (!text || !*text || *text == '0') return 0;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9' || n > (UINT64_MAX - unsigned(*text - '0')) / 10) return 0;
    n = n * 10 + unsigned(*text - '0');
  }
  return n;
}
bool metadataSame(const CatalogMetadata& a, const CatalogMetadata& b) {
  return a.alias == b.alias && a.title == b.title && a.series == b.series && a.sequence == b.sequence &&
         a.authorCount == b.authorCount && a.authors == b.authors && a.formatCount == b.formatCount &&
         a.formats == b.formats && a.seriesAlias == b.seriesAlias && a.added == b.added && a.updated == b.updated &&
         a.lastOpened == b.lastOpened && a.artwork == b.artwork && a.detail == b.detail &&
         a.fractionKnown == b.fractionKnown && (!a.fractionKnown || a.fraction == b.fraction) &&
         a.reading == b.reading && a.artworkKnown == b.artworkKnown && a.artworkPresent == b.artworkPresent &&
         a.titleTruncated == b.titleTruncated;
}
}  // namespace
bool DeltaRefresh::marked(const std::array<uint8_t, DeltaWorkspace::Bits>& bits, uint32_t n) {
  return n < storage::Index::MaxBooks && (bits[n / 8] & (1u << (n % 8)));
}
void DeltaRefresh::set(std::array<uint8_t, DeltaWorkspace::Bits>& bits, uint32_t n) {
  if (n < storage::Index::MaxBooks) bits[n / 8] |= uint8_t(1u << (n % 8));
}
bool DeltaRefresh::oldMetadata(uint32_t& ordinal, bool& different) {
  storage::IndexReference ref;
  if (!store_.index().findReference(alias(row_.alias.data()), ref, &ordinal)) {
    different = true;
    return true;
  }
  bool known = false;
  const bool same = store_.metadataMatches(ref, row_, known);
  if (known) {
    different = !same;
    return true;
  }
  void* bytes = scratch_;
  size_t size = capacity_;
  if (!std::align(alignof(CatalogMetadata), sizeof(CatalogMetadata), bytes, size)) return false;
  // Reuse idle journal scratch; a second 11 KiB catalog row is never allocated.
  auto* incoming = ::new (bytes) CatalogMetadata(static_cast<const CatalogMetadata&>(row_));
  const bool ok = store_.read({store_.index().provenance(), ordinal}, row_);
  different = ok && !metadataSame(*incoming, row_);
  static_cast<CatalogMetadata&>(row_) = *incoming;
  incoming->~CatalogMetadata();
  return ok;
}
bool DeltaRefresh::recent(uint64_t since) {
  if (!port_.start({{}, "original", CatalogFeed::Recent, since, {}})) return false;
  while (port_.permitted()) {
    const auto step = source_.next(row_);
    if (step == CatalogStep::Error) return false;
    if (step == CatalogStep::End) {
      source_.cancel();
      return true;
    }
    uint32_t ordinal = UINT32_MAX;
    bool different = false;
    if (!oldMetadata(ordinal, different)) return false;
    if (different && ordinal != UINT32_MAX) set(w_.dirty, ordinal);
  }
  return false;
}
bool DeltaRefresh::inventory(std::string_view device) {
  if (!inventory_.retireStage() || !inventory_.begin() || !port_.start({device, "original", CatalogFeed::Inventory}))
    return false;
  uint32_t count = 0;
  uint64_t last = 0;
  while (port_.permitted()) {
    const auto step = source_.next(row_);
    if (step == CatalogStep::Error) return false;
    if (step == CatalogStep::End) {
      source_.cancel();
      const bool ok = inventory_.commit();
      inventory_.cancel();
      return ok;
    }
    const auto id = alias(row_.alias.data());
    if (!id || id <= last || count >= storage::Index::MaxBooks) return false;
    last = id;
    storage::IndexReference old;
    uint32_t ordinal = 0;
    if (!store_.index().findReference(id, old, &ordinal) || marked(w_.dirty, ordinal) ||
        !store_.inventoryMatches(old, row_))
      set(w_.seen, count);
    record_ = {};
    record_.title = row_.title;
    record_.titleTruncated = row_.titleTruncated;
    if (!inventory_.append(row_, record_) || !source_.checkpoint()) return false;
    ++count;
    port_.progress(1, count, store_.index().count());
  }
  return false;
}
bool DeltaRefresh::state() {
  // List rows are the only complete signal for unclocked read-state changes.
  // This is one bounded streaming census, never detail/rolling validation.
  if (!port_.start({{}, "original", CatalogFeed::Metadata})) return false;
  uint32_t count = 0;
  w_.dirty.fill(0);
  while (port_.permitted()) {
    const auto step = source_.next(row_);
    if (step == CatalogStep::Error) return false;
    if (step == CatalogStep::End) {
      source_.cancel();
      return count == inventory_.index().count();
    }
    storage::IndexReference ref;
    uint32_t ordinal = 0;
    if (!inventory_.index().findReference(alias(row_.alias.data()), ref, &ordinal) || marked(w_.dirty, ordinal))
      return false;
    set(w_.dirty, ordinal);
    uint32_t old = UINT32_MAX;
    bool different = false;
    if (!oldMetadata(old, different)) return false;
    if (different) set(w_.seen, ordinal);
    ++count;
    port_.progress(2, count, inventory_.index().count());
  }
  return false;
}
bool DeltaRefresh::stage(std::string_view device, bool rebind) {
  if (!store_.retireStage() || !store_.begin(true)) return false;
  const auto total = inventory_.index().count();
  for (uint32_t first = 0; first < total; first += DeltaWorkspace::Batch) {
    const auto count = std::min<uint32_t>(DeltaWorkspace::Batch, total - first);
    size_t length = 0;
    unsigned wanted = 0;
    for (uint32_t n = 0; n < count; ++n) {
      auto& slot = w_.slots[n];
      slot = {};
      storage::IndexReference current;
      if (!inventory_.index().reference({inventory_.index().provenance(), first + n}, current)) return false;
      slot.alias = current.alias;
      slot.changed = rebind || marked(w_.seen, first + n) || !store_.index().findReference(slot.alias, slot.ref);
      if (slot.changed) {
        const int added = snprintf(w_.ids.data() + length, w_.ids.size() - length, "%s%llu", length ? "," : "",
                                   static_cast<unsigned long long>(slot.alias));
        if (added < 0 || size_t(added) >= w_.ids.size() - length) return false;
        length += size_t(added);
        ++wanted;
      }
    }
    if (wanted) {
      if (!port_.start({device, "original", CatalogFeed::Selected, 0, {w_.ids.data(), length}})) return false;
      unsigned received = 0;
      while (port_.permitted()) {
        const auto step = source_.next(row_);
        if (step == CatalogStep::Error) return false;
        if (step == CatalogStep::End) break;
        const auto id = alias(row_.alias.data());
        DeltaWorkspace::Slot* slot = nullptr;
        for (uint32_t n = 0; n < count; ++n)
          if (w_.slots[n].alias == id) {
            slot = &w_.slots[n];
            break;
          }
        if (!slot || !slot->changed || slot->received) return false;
        record_ = {};
        record_.title = row_.title;
        record_.titleTruncated = row_.titleTruncated;
        if (!inventory_.mergeFiles(row_, scratch_, capacity_) || !port_.bind(row_, record_) ||
            !store_.stageRow(row_, record_, slot->ref))
          return false;
        slot->received = true;
        ++received;
        ++changed;
      }
      source_.cancel();
      if (received != wanted) return false;
    }
    for (uint32_t n = 0; n < count; ++n)
      if (!port_.permitted() || !store_.appendReference(w_.slots[n].ref)) return false;
    port_.progress(3, first + count, total);
  }
  return port_.permitted();
}
DeltaResult DeltaRefresh::run(std::string_view device, bool rebind) {
  [[maybe_unused]] const auto started = port_.milliseconds();
  changed = removed = 0;
  if (!store_.recover()) return DeltaResult::Failed;
  if (!store_.index().ready() || !store_.index().compact() || !store_.hasFingerprints() ||
      !store_.totals().updatedThrough)
    return DeltaResult::BaselineNeeded;
  struct Close {
    CatalogSource& source;
    storage::ProjectionStore& a;
    storage::ProjectionStore& b;
    ~Close() {
      source.cancel();
      a.cancel();
      b.cancel();
    }
  } close{source_, store_, inventory_};
  const auto prior = store_.totals();
  const auto before = store_.index().count();
  uint64_t watermark = 0;
  if (!port_.permitted() || !port_.clock(watermark) || watermark < prior.updatedThrough) return DeltaResult::Failed;
  w_.dirty.fill(0);
  w_.seen.fill(0);
  const auto since = prior.updatedThrough > 120000 ? prior.updatedThrough - 120000 : 0;
  if (!recent(since) || !inventory(device) || !state()) return DeltaResult::Failed;
  // Count removed aliases exactly, rather than inferring from a net total.
  for (uint32_t n = 0; n < before; ++n) {
    storage::IndexReference ref, found;
    if (!port_.permitted() || !store_.index().reference({store_.index().provenance(), n}, ref))
      return DeltaResult::Failed;
    if (!inventory_.index().findReference(ref.alias, found)) ++removed;
  }
  auto totals = source_.totals();
  totals.updatedThrough = watermark;
  if (!stage(device, rebind) || !store_.commit(totals) || !store_.retireStage() || !inventory_.retireStage())
    return DeltaResult::Failed;
  LOG_INF("BSC", "Delta committed: elapsedMs=%u changed=%u removed=%u rows=%u",
          uint32_t(port_.milliseconds() - started), changed, removed, store_.index().count());
  return DeltaResult::Complete;
}
}  // namespace booksync::server
