// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LifecycleMatch.h"
#include "booksync/reader/Capture.h"
#include "booksync/services/CatalogSource.h"
#include "booksync/services/DownloadSource.h"
#include "booksync/storage/SourceFile.h"
#include "booksync/storage/SourcePaths.h"
namespace booksync::server {
// F07-backed, retained match receipts. Routing is private server book alias;
// authority remains the complete captured scope/source/revision/response tuple.
// A book with several local editions stays unresolved rather than choosing one.
class MatchBindings final {
 public:
  MatchBindings(storage::ScopeView scope, storage::SourceFile::Closed admitted, void* context,
                bool (*closed)(void*, const char*) = nullptr)
      : scope_(scope), admitted_(admitted), context_(context), closed_(closed) {}
  bool remember(const storage::JournalEntry& confirmed, char* scratch, size_t capacity);
  bool bind(const CatalogRow&, storage::IndexRecord&, char* scratch, size_t capacity, uint64_t* file = nullptr);
  storage::MatchStatus retainedCopyClaim(const CatalogRow&, std::string_view file, DownloadSpec&, char*, size_t,
                                         bool keepRevision = false);
  bool replaced(const DownloadSpec&, char* scratch, size_t capacity);
  bool acquired(const DownloadSpec&, char* scratch, size_t capacity);

 private:
  storage::ScopeView scope_;
  storage::SourceFile::Closed admitted_;
  void* context_;
  bool (*closed_)(void*, const char*);
  std::array<std::array<char, 128>, 3> paths_{};
  std::array<char, 1025> candidate_{};
  // Reused for every catalog row. The decoded full tuples exceed the small
  // worker-stack policy; retaining metadata avoids a heap allocation per row.
  struct Workspace {
    MatchCheckpoint matched{}, priorProof{};
    reader::OpenCapture opened{}, priorOpened{};
    storage::JournalEntry entry{};
  } workspace_;
  bool link(const DownloadSpec&, char*, size_t, bool first);
  bool storeReceipt(const storage::JournalEntry&, char* scratch, size_t capacity, std::string_view document);
  bool route(std::string_view book);
  storage::SourcePaths sourcePaths_;
  bool retainSource(const storage::JournalEntry&);
  storage::PublishPaths paths() const { return {paths_[0].data(), paths_[1].data(), paths_[2].data()}; }
};
}  // namespace booksync::server
