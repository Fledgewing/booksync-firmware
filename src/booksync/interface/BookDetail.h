// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Delivery.h"
#include "booksync/interface/Queries.h"
namespace booksync {
enum class DetailScene : uint8_t {
  Local,
  Remote,
  Offline,
  OfflineRemote,
  Metadata,
  Menu,
  Limited,
  Consent,
  ConnectError,
  Files,
  Download,
  DownloadUnknown,
  Canceling,
  Canceled,
  DownloadError,
  AuthError,
  SpaceError,
  VerifyError,
  LinkError,
  Ready,
  Missing,
  OpenError,
  Status,
  StatusError,
  UndoStale,
  Remove,
  RemoveBlocked,
  RemoveError,
  Removed
};
enum class DetailAction : uint8_t {
  Begin,
  Metadata,
  Download,
  Connect,
  ChooseFile,
  CancelDownload,
  Retry,
  MarkRead,
  MarkUnread,
  Undo,
  ReleaseUndo,
  PreviewRemoval,
  Remove,
  Close
};
struct DetailRequest {
  BookKey book{};
  DeliveryTicket owner{};
  uint64_t request = 0, revision = 0, token = 0, operation = 0;
  DetailAction action = DetailAction::Begin;
  uint64_t choice = 0;
  uint8_t page = 0;
};
struct DetailFile {
  std::array<char, 64> label{};
  uint64_t choice = 0;
};
// One bounded page, never a wire object. Worker resolves files, opaque choice /
// removal / Undo tokens and source capabilities. No identifiers or paths here.
struct DetailCore {
  DeliveryTicket owner{};
  uint64_t request = 0, revision = 0, token = 0, operation = 0;

  uint64_t received = 0, total = 0;
  uint8_t fileCount = 0, page = 0, pages = 1, percent = 0, rating = 0;
  uint16_t savedAgeDays = 0;
  bool savedAgeKnown = false;
  DetailScene scene = DetailScene::Offline;
  Availability availability = Availability::NotSaved;
  QueryShow status = QueryShow::Unknown;
  bool canOpen = false, canDownload = false, canStatus = false, canRemove = false, canUndo = false;
  bool online = false, descriptionKnown = false, ratingKnown = false, progressKnown = false;
};
enum class DetailTextField : uint8_t { Author, Series, SeriesKey, Description, Sequence };
struct DetailTextSlice {
  std::array<char, 128> text{};
};
struct BookDetail : DetailCore {
  BookRow book{};
  std::array<char, 96> author{}, series{};
  std::array<char, 64> seriesKey{};
  std::array<char, 32> sequence{};
  std::array<char, 512> description{};
  std::array<DetailFile, 4> files{};
};
static_assert(sizeof(DetailCore) <= 256);
static_assert(sizeof(BookDetail) <= LibraryBytes);
static_assert(sizeof(DetailRequest) <= 256);
}  // namespace booksync
