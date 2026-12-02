// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationLocator.h"

#include <ChapterTextAnchor.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

namespace booksync::server {
namespace {
bool absolute(std::string_view value, size_t limit) {
  return !value.empty() && value[0] == '/' && value.size() < limit && value.find('\0') == value.npos &&
         value.find("/../") == value.npos && value.find("/./") == value.npos && value.find("//") == value.npos &&
         !value.ends_with("/..") && !value.ends_with("/.");
}
bool unavailable() {
  LOG_ERR("BAL", "Exact native annotation location unavailable");
  return false;
}
}  // namespace
EpubAnnotationLocator::EpubAnnotationLocator() = default;
EpubAnnotationLocator::~EpubAnnotationLocator() = default;
bool EpubAnnotationLocator::bind(std::string_view path, std::string_view cache, Admission admission, void* context) {
  release();
  admission_ = nullptr;
  if (!admission || !absolute(path, path_.size()) || !absolute(cache, cache_.size()) ||
      !cache.starts_with("/.booksync/") || !admission(context))
    return unavailable();
  std::memcpy(path_.data(), path.data(), path.size());
  path_[path.size()] = 0;
  std::memcpy(cache_.data(), cache.data(), cache.size());
  cache_[cache.size()] = 0;
  admission_ = admission;
  context_ = context;
  return true;
}
bool EpubAnnotationLocator::load() {
  if (!admission_ || !admission_(context_)) {
    release();
    return unavailable();
  }
  if (book_ && anchors_) return true;
  // The EPUB engine needs variable path strings and metadata. Its owner and
  // fixed annotation parser workspace are fallible phase allocations, reused
  // for all records and released before HTTP. Reader caches are never selected.
  book_ = makeUniqueNoThrow<Epub>(std::string(path_.data()), std::string(cache_.data()));
  if (!book_ || !book_->load(true, true, Epub::XLocationLoadMode::Immediate, false) || !admission_(context_)) {
    release();
    return unavailable();
  }
  view_ = std::shared_ptr<Epub>(std::shared_ptr<Epub>{}, book_.get());
  anchors_ = makeUniqueNoThrow<ChapterTextAnchor>(admission_, context_);
  if (!anchors_) {
    release();
    return unavailable();
  }
  return true;
}
bool EpubAnnotationLocator::nativePosition(const progress_record::Fields& native, char* output, size_t capacity,
                                           double& fraction) {
  if (!native.hasVisibleTextOffset || !load() || native.spineIndex >= book_->getSpineItemsCount() ||
      !anchors_->locate(view_, native.spineIndex, native.visibleTextOffset, ChapterTextAnchor::Edge::Start, output,
                        capacity, ChapterTextAnchor::Coordinates::Current))
    return unavailable();
  ChapterTextAnchor::Point point;
  if (!anchors_->resolve(view_, output, point, ChapterTextAnchor::Coordinates::Current) || !point.total)
    return unavailable();
  fraction = book_->calculateProgress(native.spineIndex, static_cast<float>(point.offset) / point.total);
  return fraction >= 0 && fraction <= 1;
}
void EpubAnnotationLocator::release() {
  anchors_.reset();
  view_.reset();
  book_.reset();
}
bool EpubAnnotationLocator::nativeBookmark(const Bookmark& value, char* output, size_t capacity) {
  if (output && capacity) output[0] = 0;
  return load() && anchors_->paragraph(view_, value.spineIndex, value.paragraphIndex, output, capacity,
                                       ChapterTextAnchor::Coordinates::Source);
}
bool EpubAnnotationLocator::nativeHighlight(const Clipping& value, char* start, char* end, size_t capacity) {
  if (start && capacity) start[0] = 0;
  if (end && capacity) end[0] = 0;
  if (!start || !end || start == end || !clippingHasSourceRange(value) || !load()) return unavailable();
  if (!anchors_->locate(view_, value.spineIndex, value.sourceStart, ChapterTextAnchor::Edge::Start, start, capacity,
                        ChapterTextAnchor::Coordinates::Source) ||
      !anchors_->locate(view_, value.spineIndex, value.sourceEnd, ChapterTextAnchor::Edge::End, end, capacity,
                        ChapterTextAnchor::Coordinates::Source)) {
    start[0] = end[0] = 0;
    return unavailable();
  }
  return true;
}
bool EpubAnnotationLocator::bookmark(std::string_view xpath, Bookmark& output) {
  output = {};
  if (!load()) return false;
  ChapterTextAnchor::Point point;
  if (!anchors_->resolve(view_, xpath, point, ChapterTextAnchor::Coordinates::Source)) return unavailable();
  output.spineIndex = point.spine;
  output.paragraphIndex = point.hasParagraph ? point.paragraph : UINT16_MAX;
  output.progress = static_cast<float>(point.offset) / point.total;
  return true;
}
bool EpubAnnotationLocator::highlight(std::string_view start, std::string_view end, Clipping& output) {
  output = {};
  if (!load()) return false;
  ChapterTextAnchor::Point a, b;
  if (!anchors_->resolve(view_, start, a, ChapterTextAnchor::Coordinates::Source) ||
      !anchors_->resolve(view_, end, b, ChapterTextAnchor::Coordinates::Source) || a.spine != b.spine ||
      a.offset >= b.offset || b.offset == UINT32_MAX)
    return unavailable();
  output.spineIndex = a.spine;
  output.sourceStart = a.offset;
  output.sourceEnd = b.offset;
  output.paragraphIndex = a.hasParagraph ? a.paragraph : UINT16_MAX;
  return true;
}
}  // namespace booksync::server
