// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <BookmarkStore.h>
#include <ClippingStore.h>

#include <array>
#include <memory>
#include <string_view>

#include "activities/reader/ProgressRecord.h"

class Epub;
class ChapterTextAnchor;
namespace booksync::server {
class AnnotationLocator {
 public:
  using Admission = bool (*)(void*);
  virtual ~AnnotationLocator() = default;
  virtual bool bind(std::string_view book, std::string_view privateCache, Admission, void*) = 0;
  virtual bool nativeBookmark(const Bookmark&, char*, size_t) = 0;
  virtual bool nativeHighlight(const Clipping&, char* start, char* end, size_t) = 0;
  virtual bool bookmark(std::string_view, Bookmark&) = 0;
  virtual bool highlight(std::string_view start, std::string_view end, Clipping&) = 0;
  // Release XML/EPUB workspaces before returning to the network exchange/ack.
  virtual void release() = 0;
};
class EpubAnnotationLocator final : public AnnotationLocator {
 public:
  EpubAnnotationLocator();
  ~EpubAnnotationLocator() override;
  bool bind(std::string_view, std::string_view, Admission, void*) override;
  bool nativeBookmark(const Bookmark&, char*, size_t) override;
  bool nativeHighlight(const Clipping&, char*, char*, size_t) override;
  bool bookmark(std::string_view, Bookmark&) override;
  bool highlight(std::string_view, std::string_view, Clipping&) override;
  bool nativePosition(const progress_record::Fields&, char*, size_t, double&);
  void release() override;

 private:
  std::array<char, 1025> path_{};
  std::array<char, 192> cache_{};
  Admission admission_ = nullptr;
  void* context_ = nullptr;
  std::unique_ptr<Epub> book_;
  // Non-owning alias: ownership remains in the fallibly allocated unique_ptr.
  // No allocating shared_ptr control block; the synchronous mapper borrows it.
  std::shared_ptr<Epub> view_;
  std::unique_ptr<ChapterTextAnchor> anchors_;
  bool load();
};
static_assert(sizeof(EpubAnnotationLocator) <= 1536);
}  // namespace booksync::server
