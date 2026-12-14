// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ProjectionStore.h"
#include "booksync/interface/Queries.h"
namespace booksync::storage {
// Disposable, generation-scoped primary-author/series directories. Building
// uses transient bounded PSRAM sorting on S3, with external merge fallback.
class BrowseIndex {
 public:
  explicit BrowseIndex(ProjectionStore& store) : store_(store) {}
  enum class BuildMode : uint8_t { Automatic, External };
  bool prepare(BuildMode mode = BuildMode::Automatic);
  Availability read(QueryGroup, uint32_t ordinal, QueryEntry&, uint32_t& total, void* scratch, size_t capacity);

 private:
  ProjectionStore& store_;
};
}  // namespace booksync::storage
