// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ProjectionStore.h"
#include "booksync/interface/Queries.h"
namespace booksync::storage {
// Disposable, generation-scoped primary-author/series directories. Building
// uses bounded external merge runs, never a catalog-sized RAM allocation.
class BrowseIndex {
 public:
  explicit BrowseIndex(ProjectionStore& store) : store_(store) {}
  bool prepare();
  Availability read(QueryGroup, uint32_t ordinal, QueryEntry&, uint32_t& total, void* scratch, size_t capacity);

 private:
  ProjectionStore& store_;
};
}  // namespace booksync::storage
