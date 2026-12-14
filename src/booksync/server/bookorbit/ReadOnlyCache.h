// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "LifecycleProgress.h"
#include "LifecycleState.h"
#include "booksync/storage/SourcePaths.h"
namespace booksync::server {
// Disposable per-run transport memo. Full tuple and independent run nonce are
// checked; these bytes never acknowledge lifecycle work or prove a PUT commit.
class ReadOnlyCache {
 public:
  void begin(storage::ScopeView scope, const std::array<uint8_t, 16>& run) {
    scope_ = scope;
    run_ = run;
  }
  void workspace(char* bytes, size_t size) {
    borrowed_ = true;
    scratch_ = bytes;
    capacity_ = size;
  }
  bool load(const storage::SourceIdentity&, bool progress, std::string_view&);
  bool save(const storage::SourceIdentity&, bool progress, std::string_view);

 private:
  storage::ScopeView scope_{};
  std::array<uint8_t, 16> run_{};
  storage::SourcePaths paths_;
  // Production phases supply an existing bounded buffer. Standalone memo
  // users allocate the 2 KiB default only on first use, not throughout catalog.
  std::unique_ptr<char[]> owned_;
  char* scratch_ = nullptr;
  size_t capacity_ = 0;
  bool borrowed_ = false;
  bool prepare();
};
class MemoProgress final : public ProgressTransport {
 public:
  MemoProgress(ProgressTransport& wire, ReadOnlyCache& cache, const storage::SourceIdentity& source,
               ProgressReply (*saved)(void*) = nullptr, void* context = nullptr)
      : saved_(saved), context_(context), wire_(wire), cache_(cache), source_(source) {}

  bool readOnly() const { return readOnly_; }

 protected:
  ProgressReply request(const SyncWriterToken&, std::string_view, std::string_view, const ProgressQuery&,
                        bool) override;

 private:
  bool readOnly_ = false;
  ProgressReply (*saved_)(void*);
  void* context_;
  ProgressTransport& wire_;
  ReadOnlyCache& cache_;
  const storage::SourceIdentity& source_;
};
class MemoState final : public StateTransport {
 public:
  MemoState(StateTransport& wire, ReadOnlyCache& cache, const storage::SourceIdentity& source,
            StateReply (*saved)(void*) = nullptr, void* context = nullptr)
      : saved_(saved), context_(context), wire_(wire), cache_(cache), source_(source) {}
  StateReply exchange(const SyncWriterToken&, const StateQuery&, bool) override;
  bool readOnly() const { return readOnly_; }

 private:
  bool readOnly_ = false;
  StateReply (*saved_)(void*);
  void* context_;
  StateTransport& wire_;
  ReadOnlyCache& cache_;
  const storage::SourceIdentity& source_;
};
}  // namespace booksync::server
