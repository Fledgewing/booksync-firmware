#pragma once

#include <array>
#include <cstdint>

#include "booksync/interface/CollectionWidgets.h"
#include "booksync/interface/ContinueValues.h"
#include "booksync/interface/Identity.h"
#include "booksync/interface/WidgetBuild.h"

namespace booksync {
// Presentation values, never wire IDs, credentials or mutable store handles.
// Identity bytes come from F08 evidence; unknown values remain explicit.
enum class Availability : uint8_t { NotSaved, Ready, Unsupported, Unavailable, Off };
struct Snapshot {
  Availability catalog = Availability::NotSaved;
  uint32_t generation = 0;
  uint32_t accountEpoch = 0;
  bool canOpenLastBook = false;
  bool upgradeNoticePending = false;
  bool upgradeRecoveryRequired = false;
  bool quickRefreshReady = false;  // Committed remote baseline has comparison data and a watermark.
};
struct CatalogPreparation {
  uint32_t preparedBooks = 0, preparationBooks = 0;
  bool preparingCatalog = false, failed = false;
};
static_assert(sizeof(CatalogPreparation) <= 16);
}  // namespace booksync

namespace booksync {
constexpr uint16_t LibraryRows = 24;
constexpr uint32_t LibraryBytes = 16384;
enum class WindowSource : uint8_t {
  OnDevice,
  Continue,
  Recent,
  UpNext,
  WantToRead,
  Unopened,
  Random,
  FinishedYear,
  PickBackUp,
  AlsoReading,
  AllFinished,
  LibrarySummary,
  ListsPreview,
  Recommended,
  NamedList,
  Unknown
};

enum class CatalogDestination : uint8_t { Library, Authors, Series, Collections, Lists, SavedList, BookList };
struct CatalogRoute {
  CatalogDestination destination = CatalogDestination::Library;
  ListKey list{};
  WindowSource source = WindowSource::Unknown;
  std::array<char, 64> caption{};
#if BOOKSYNC_WIDGET_NAMED_LIST
  uint64_t scopeId = 0;  // Opaque Library identity, never a row ordinal or evaluated rule.
#endif
};

enum class WindowPresentation : uint8_t { Full, Preview };
struct WindowRequest {
  uint32_t offset = 0;
  uint16_t limit = 12;
  uint32_t bytes = LibraryBytes;
  WindowSource source = WindowSource::OnDevice;
  WindowPresentation presentation = WindowPresentation::Full;
#if BOOKSYNC_WIDGET_NAMED_LIST
  uint64_t scopeId = 0;
#endif
  bool operator==(WindowRequest other) const {
#if BOOKSYNC_WIDGET_NAMED_LIST
    if (scopeId != other.scopeId) return false;
#endif
    if (source != other.source || presentation != other.presentation || offset != other.offset) return false;
    return limit == other.limit ? bytes == other.bytes : false;
  }
};
constexpr uint8_t LibraryBatchRequests = 16;
struct WindowBatchRequest {
  std::array<WindowRequest, LibraryBatchRequests> windows{};
  uint32_t bytes = LibraryBytes;
  uint16_t rows = LibraryRows;
  uint8_t count = 0;
  uint16_t statsWidgets = 0;
  uint8_t personalWidgets = 0;
  uint32_t personalPick = 0;
  uint8_t timeWidgets = 0;
  bool battery = false;
  bool achievements = false;
  bool dust = false;
  bool word = false;
  bool buddy = false;
  bool syncWidget = false;
  uint8_t deviceWidgets = 0;
  bool nextStop = false;
};
struct WindowSpan {
  WindowRequest request{};
  uint32_t total = 0, bytes = 0, ageDays = 0;
  uint16_t first = 0, count = 0, materializedRows = 0, year = 0;
  Availability availability = Availability::NotSaved;
  bool stale = false, ageKnown = false;
#if BOOKSYNC_WIDGET_NAMED_LIST
  std::array<char, 40> scopeCaption{};
#endif
};
struct BookRow {
  BookKey key{};
  std::array<uint8_t, 16> book{}, edition{};
  std::array<uint8_t, 32> revision{};
  std::array<char, 96> title{};
  uint32_t page = 0, pages = 0, seconds = 0;
  uint8_t progressPercent = 0;
  // Pack display flags so adding remote progress does not grow every C3 row.
  bool progressKnown : 1 = false, finished : 1 = false;
  bool identityKnown : 1 = false, readingKnown : 1 = false, statsKnown : 1 = false, titleTruncated : 1 = false;
  void clear() {
    key = {};
    book.fill(0);
    edition.fill(0);
    revision.fill(0);
    title.fill(0);
    page = pages = seconds = 0;
    progressPercent = 0;
    progressKnown = finished = identityKnown = readingKnown = statsKnown = titleTruncated = false;
  }
};
enum class FileAvailability : uint8_t { Unknown, OnCard, ServerOnly };
struct LibraryWindow {
  ContinueValues resume{};
  LibraryWidgetValues librarySummary{};
  ListsWidgetValues savedLists{}, expandedLists{};
  uint64_t publication = 0;  // Non-reused in-process content revision, independent of catalog/capture IDs.
  Provenance provenance{};
  WindowRequest request{};
  std::array<BookRow, LibraryRows> rows{};
  // File truth belongs to this published window, independently of identity/cover.
  std::array<FileAvailability, LibraryRows> fileAvailability{};
  std::array<WindowSpan, LibraryBatchRequests> windows{};
  uint8_t windowCount = 0;
  uint32_t total = 0, bytes = 0;
  uint16_t count = 0;
  Availability availability = Availability::NotSaved;
  bool stale = false;
};
struct Subscription {
  uint64_t sequence = 0, lifetime = 0;
  bool live = false;
};
static_assert(sizeof(LibraryWindow) <= LibraryBytes);
}  // namespace booksync
