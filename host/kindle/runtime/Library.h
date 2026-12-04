// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <pthread.h>

#include "ReaderAdapter.h"
#include "Vault.h"
#include "booksync/interface/Library.h"
namespace booksync::posix {
// POSIX composition of existing public Library methods. Main IPC thread owns
// mutations; one joined worker performs downloads. All UI values are cached.
class ReaderLibrary final : public booksync::Library {
 public:
  ReaderLibrary(ReaderAdapter&, Vault&, int downloads, std::atomic<bool>& cancel);
  ~ReaderLibrary() override;
  bool restore();
  Capabilities capabilities() const override { return adapter_.capabilities(); }
  Snapshot snapshot() const override { return adapter_.cachedSnapshot(); }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  AccountView accountView() const override;
  CommandStatus submitAccount(AccountFormRequest, AccountEntry&) override;
  bool requestQuery(const QueryRequest&) override;
  void readQuery(QueryResult& out) const override { out = query_; }
  CommandStatus showBookDetails(BookKey) override;
  BookRow detailBookRow() const override { return detail_.book; }
  DetailCore detailCore() const override { return detail_; }
  DetailTextSlice detailText(DetailTextField, uint8_t) const override;
  void readDownloadChoices(BookKey, DownloadChoices&) const override;
  CommandStatus download(BookKey, uint8_t) override;
  DownloadStatus downloadStatus(uint64_t) const override;
  DownloadStatus bookDownloadStatus(BookKey key) const override {
    return key == transferBook_ ? downloadStatus(job_) : DownloadStatus{};
  }
  CommandStatus cancelDownload(uint64_t) override;

 private:
  ReaderAdapter& adapter_;
  Vault& vault_;
  int downloads_;
  std::atomic<bool>& cancel_;
  bool signedIn_ = false;
  uint32_t generation_ = 0;
  uint64_t job_ = 0;
  pthread_t worker_{};
  bool workerRunning_ = false;
  BookKey transferBook_{};
  uint8_t transferChoice_ = 0;
  bool joinWorker();
  static void* transferWorker(void*);
  std::atomic<uint64_t> received_{0};
  std::atomic<DownloadState> state_{DownloadState::Missing};
  // Host-only owned workspaces (~290 KiB). Once per daemon, outside C3 builds;
  // fixed bounds avoid page-to-page allocation churn and keep borrowed rows alive.
  std::array<CatalogRow, LibraryRows> rows_{};
  CatalogRow scratch_{};
  QueryResult query_{};
  BookDetail detail_{};
  std::array<uint8_t, Vault::Maximum> secret_{};
  bool known(BookKey) const;
  bool busy() const;
};
}  // namespace booksync::posix
