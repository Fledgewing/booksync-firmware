// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <pthread.h>

#include "ReaderAdapter.h"
#include "Vault.h"
#include "booksync/interface/Library.h"
#include "booksync/services/Queries.h"
#include "booksync/storage/ProjectionStore.h"
namespace booksync::posix {
// POSIX composition of existing public Library methods. Main IPC thread owns
// mutations; one joined worker performs downloads. All UI values are cached.
class ReaderLibrary final : public booksync::Library {
 public:
  ReaderLibrary(ReaderAdapter&, Vault&, int downloads, std::atomic<bool>& cancel);
  ~ReaderLibrary() override;
  bool restore();
  bool signOut();
  bool refreshCatalog();
  bool catalogRow(BookKey, CatalogRow&);
  bool catalogReady() const { return catalog_ && catalog_->index().ready(); }
  uint32_t catalogCount() const { return catalog_ ? catalog_->index().count() : 0; }
  Provenance catalogProvenance() const { return catalog_ ? catalog_->index().provenance() : Provenance{}; }
  std::string_view owner() const { return signedIn_ ? std::string_view(owner_.data()) : std::string_view{}; }
  ReaderAdapter& adapter() { return adapter_; }
  std::string downloadPath() const;
  std::string currentDestination() const {
    return destination_.empty() ? std::string{} : managedRoot_ + "/" + destination_;
  }
  std::string_view managedRoot() const { return managedRoot_; }
  bool destination(std::string_view);
  bool transportBusy() const { return busy(); }
  bool cancelRequested() const { return userCanceled_; }
  bool queryReady() const { return query_.availability == Availability::Ready; }
  const QueryResult& queryResult() const { return query_; }
  bool resolveKey(std::string_view, BookKey&) const;
  static std::string encodeKey(BookKey);
  bool resumeTransfer(uint64_t);
  bool waitDownload() { return joinWorker() && state_.load() == DownloadState::Complete; }
  uint64_t transferId() const { return job_; }
  BookKey transferKey() const { return transferBook_; }
  void managedRoot(std::string_view root) { managedRoot_ = root; }
  bool setScope(const CredentialCapture&);
  bool rememberCopy(BookKey, std::string_view path, std::string_view document, const storage::SourceIdentity&);
  std::string localPath(BookKey, storage::SourceIdentity* = nullptr, std::string* document = nullptr) const;
  bool localBook(std::string_view path, std::string_view document, BookKey&);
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
  std::array<char, 65> owner_{};
  std::unique_ptr<storage::ProjectionStore> catalog_;
  std::unique_ptr<StoredQuerySource> querySource_;
  std::unique_ptr<Queries> queries_;
  storage::IndexRecord indexRow_{};
  std::string managedRoot_;
  mutable std::array<std::array<char, 128>, 3> copyPaths_{};
  mutable storage::LifecycleJournal copies_{{copyPaths_[0].data(), copyPaths_[1].data(), copyPaths_[2].data()}};
  mutable bool copiesHealthy_ = true;
  bool copyRegistry(std::string_view) const;
  mutable std::array<char, 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                               storage::LifecycleJournal::MaxCheckpoint>
      copyScratch_{};
  uint64_t job_ = 0, resumedId_ = 0;
  pthread_t worker_{};
  bool workerRunning_ = false;
  BookKey transferBook_{};
  uint8_t transferChoice_ = 0;
  bool joinWorker();
  static void* transferWorker(void*);
  std::atomic<uint64_t> received_{0};
  std::atomic<DownloadState> state_{DownloadState::Missing};
  // Host-only reusable normalized rows: one cursor and one immutable transfer
  // selection. The shared ProjectionStore holds the catalog on disk.
  mutable CatalogRow scratch_{};
  CatalogRow transferRow_{};
  std::string destination_;
  QueryResult query_{};
  BookDetail detail_{};
  std::array<uint8_t, Vault::Maximum> secret_{};
  bool known(BookKey) const;
  bool busy() const;
  bool recoverTransfer();
  bool persistTransfer() const;
  std::array<std::array<char, 128>, 3> transferPaths_{};
  mutable storage::LifecycleJournal transferJournal_{
      {transferPaths_[0].data(), transferPaths_[1].data(), transferPaths_[2].data()}};
  mutable uint64_t transferRecord_ = 0;
  mutable DownloadState persistedState_ = DownloadState::Missing;
  mutable std::array<char, 1024> transferBytes_{};
  DownloadError recoveredError_ = DownloadError::None;
  bool userCanceled_ = false;
};
}  // namespace booksync::posix
