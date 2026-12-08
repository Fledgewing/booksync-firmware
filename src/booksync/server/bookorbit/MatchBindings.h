// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "BindingRegistryHint.h"
#include "CopyWorkspace.h"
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
  // Rebuild only at a worker boundary with catalog readers retired. After a
  // receipt mutation, reads conservatively use normal recovery until rebuild.
  bool prepareRegistryHints();
  bool registryKnownEmpty() const { return registryHintsEnabled_ && registryHints_.knownEmpty(); }
  void enableRegistryHints() {
    registryHintsEnabled_ = true;
    registryHints_.reset();
  }
  bool accepts(storage::ScopeView scope) const { return scope == scope_; }
  bool remember(const storage::JournalEntry& confirmed, char* scratch, size_t capacity);
  bool bind(const CatalogRow&, storage::IndexRecord&, char* scratch, size_t capacity, uint64_t* file = nullptr);
  storage::MatchStatus retainedCopyClaim(const CatalogRow&, std::string_view file, DownloadSpec&, char*, size_t,
                                         bool keepRevision = false);
  bool replaced(const DownloadSpec&, char* scratch, size_t capacity);
  bool acquired(const DownloadSpec&, char* scratch, size_t capacity);

 private:
  BindingRegistryHint registryHints_;
  bool registryHintsEnabled_ = false, directoryReady_ = false;
  bool registryPossible();
  storage::ScopeView scope_;
  storage::SourceFile::Closed admitted_;
  void* context_;
  bool (*closed_)(void*, const char*);
  struct ExactBindingWorkspace {
    std::array<std::array<char, 128>, 3> paths{};
    std::array<char, 1025> candidate{};
    struct Workspace {
      MatchCheckpoint matched{}, priorProof{};
      reader::OpenCapture opened{}, priorOpened{};
      storage::JournalEntry entry{};
    } workspace;
    storage::SourcePaths sourcePaths;
    storage::SourceFile probe;
    ExactBindingWorkspace(storage::SourceFile::Closed admitted, void* context) : probe(admitted, context) {}
  };
  // Created once only when exact receipt work is possible, never per row.
  CopyWorkspace<ExactBindingWorkspace> details_;
  bool prepareExactWorkspace();
  bool link(const DownloadSpec&, char*, size_t, bool first);
  bool storeReceipt(const storage::JournalEntry&, char* scratch, size_t capacity, std::string_view document);
  bool route(std::string_view book);
  bool retainSource(const storage::JournalEntry&);
  storage::PublishPaths paths() const {
    return {details_->paths[0].data(), details_->paths[1].data(), details_->paths[2].data()};
  }
};
}  // namespace booksync::server
