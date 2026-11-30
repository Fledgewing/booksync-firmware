// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/services/PersonalReading.h"
namespace booksync {
// A frozen, already-indexed selection. The provider owns filtering, membership,
// ordering and authoritative counts. bytes covers this bounded decoded preview,
// never the size of the entire catalog. Native owner zero is account independent.
struct BookListMeta {
  Provenance provenance{};
  uint32_t total = 0, saved = 0, bytes = 0, ageDays = 0;
  uint16_t year = 0;
  PersonalState state = PersonalState::NotSaved;
  bool countKnown = false, complete = false, stale = false, ageKnown = false;
#if BOOKSYNC_WIDGET_SMART_SCOPE
  uint64_t scopeId = 0;
  std::array<char, 40> scopeCaption{};
#endif
  bool operator==(const BookListMeta&) const = default;
};
struct BookListSource {
  void* context = nullptr;
  BookListMeta (*peek)(void*, WindowSource) = nullptr;
  bool (*read)(void*, WindowSource, uint32_t rank, BookRow&) = nullptr;
  FileAvailability (*file)(void*, WindowSource, uint32_t rank) = nullptr;
#if BOOKSYNC_WIDGET_SMART_SCOPE
  BookListMeta (*scopePeek)(void*, uint64_t scopeId) = nullptr;
  bool (*scopeRead)(void*, uint64_t scopeId, uint32_t rank, BookRow&) = nullptr;
  FileAvailability (*scopeFile)(void*, uint64_t scopeId, uint32_t rank) = nullptr;
#endif
  bool available(WindowRequest request) const {
#if BOOKSYNC_WIDGET_SMART_SCOPE
    if (request.source == WindowSource::SmartScope) return scopePeek && request.scopeId;
#endif
    return peek != nullptr;
  }
  bool reader(WindowRequest request) const {
#if BOOKSYNC_WIDGET_SMART_SCOPE
    if (request.source == WindowSource::SmartScope) return scopeRead != nullptr;
#endif
    return read != nullptr;
  }
  BookListMeta metadata(WindowRequest request) const {
#if BOOKSYNC_WIDGET_SMART_SCOPE
    if (request.source == WindowSource::SmartScope)
      return scopePeek ? scopePeek(context, request.scopeId) : BookListMeta{};
#endif
    return peek ? peek(context, request.source) : BookListMeta{};
  }
  bool row(WindowRequest request, uint32_t rank, BookRow& out) const {
#if BOOKSYNC_WIDGET_SMART_SCOPE
    if (request.source == WindowSource::SmartScope) return scopeRead && scopeRead(context, request.scopeId, rank, out);
#endif
    return read && read(context, request.source, rank, out);
  }
  FileAvailability availability(WindowRequest request, uint32_t rank) const {
#if BOOKSYNC_WIDGET_SMART_SCOPE
    if (request.source == WindowSource::SmartScope)
      return scopeFile ? scopeFile(context, request.scopeId, rank) : FileAvailability::Unknown;
#endif
    return file ? file(context, request.source, rank) : FileAvailability::Unknown;
  }
};
struct BookListProjection {
  static constexpr uint16_t MaxRows = 4;
  std::array<BookRow, MaxRows> books{};
  std::array<FileAvailability, MaxRows> files{};
  Provenance provenance{};
  WindowRequest request{};
  uint32_t total = 0, bytes = 0, ageDays = 0;
  uint16_t count = 0, year = 0;
#if BOOKSYNC_WIDGET_SMART_SCOPE
  std::array<char, 40> scopeCaption{};
#endif
  PersonalState state = PersonalState::NotSaved;
  bool stale = false, complete = false, ageKnown = false;
  void clear();
};
static_assert(sizeof(BookListProjection) <= 1088);
// Caller owns reusable output; only a maximum of four indexed records is read.
// Also reading and On device use three rows; the seven cover presets use four.
// No UI or transport is activated by this worker-only projection.
bool projectBookList(BookListSource, WindowRequest, ReadingScope current, uint16_t currentYear,
                     BookListProjection& out);
}  // namespace booksync
