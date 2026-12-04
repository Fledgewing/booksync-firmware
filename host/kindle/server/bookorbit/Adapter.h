// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ReaderAdapter.h"
#include "booksync/server/bookorbit/Catalog.h"
namespace booksync::server {
class PosixAdapter final : public posix::ReaderAdapter, private CatalogTransport {
 public:
  PosixAdapter(const posix::HttpOptions&, const std::atomic<bool>&);
  ~PosixAdapter() override;
  Capabilities capabilities() const override {
    Capabilities c;
    c.catalog = true;
    c.delivery = true;
    return c;
  }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  bool prepare(AccountEntry&, CredentialCapture&) override;
  bool validate(const CredentialCapture&) override;
  AuthResult restoreLogin(const CredentialCapture&) override;
  bool startCatalog(std::string_view) override;
  CatalogSource* catalogSource() override { return &catalog_; }
  bool transfer(const CatalogRow&, uint8_t, int, const std::string&, std::atomic<uint64_t>&) override;

 private:
  posix::Http http_;
  Catalog catalog_{*this};
  std::string origin_, user_, key_;
  std::string headers() const;
  int open(std::string_view) override;
  int read(char* out, size_t n) override { return http_.read(out, n); }
  int finish() override;
  void close() override { http_.close(); }
  int status_ = 0;
  // A single full normalized record, reused when revalidating selections.
  CatalogRow scratch_{};
};
}  // namespace booksync::server
