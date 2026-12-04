// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveCopies.h"

#include <KOReaderDocumentId.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "Download.h"
#include "CopyWorkspace.h"
#include "MatchBindings.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/system/NetworkPhase.h"
namespace booksync::server {
namespace {
bool copyAdmitted(void*) { return networkAdmission().permitted(); }
bool closed(void*, const char*) { return !networkAdmission().isReading(); }
uint64_t freeBytes(void*) {
  const auto total = Storage.totalBytes(), used = Storage.usedBytes();
  return total >= used ? total - used : 0;
}
bool link(void*, const DownloadSpec& spec) {
  CopyWorkspace<MatchBindings> binding(storage::ScopeView{spec.server.data(), spec.account.data()},
                                                  copyAdmitted, nullptr);
  auto scratch = copyScratch();
  if (!binding || !scratch) {
    LOG_ERR("BSC", "Copy link workspace unavailable");
    return false;
  }
  return binding->replaced(spec, reinterpret_cast<char*>(scratch.get()), 6000);
}
struct CopyPass final : DownloadTransport {
  LiveAdapter& adapter;
  HttpPort& http;
  const HttpLogin& login;
  const SyncWorkRequest& request;
  CatalogRow row{};
  storage::IndexRecord local{};
  DownloadSpec spec{};
  std::array<char, 6000> scratch{};
  bool opened = false;
  DownloadError failure = DownloadError::Unavailable;
  DownloadError error() const override {
    return http.resourceFailure() ? DownloadError::Memory
           : failure == DownloadError::Unavailable && !http.requestStarted() ? DownloadError::Busy
                                                                            : failure;
  }
  __attribute__((noinline)) CopyPass(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                                     const SyncWorkRequest& request)
      : adapter(adapter), http(http), login(login), request(request) {}
  bool permitted() const { return request.permitted && request.permitted(); }
  bool resolve(const DownloadSpec& saved, DownloadTarget& target) override {
    if (!permitted() || !adapter.startCatalog(request.device)) return false;
    auto* source = adapter.catalogSource();
    bool found = false, complete = false;
    while (permitted()) {
      const auto step = source->next(row);
      if (step == CatalogStep::End) {
        complete = true;
        break;
      }
      if (step == CatalogStep::Error) break;
      if (row.alias != saved.book) continue;
      for (unsigned i = 0; i < row.fileCount; ++i) {
        const auto& file = row.files[i];
        if (file.alias != saved.file) continue;
        if (found || file.version != saved.version || file.digest != saved.proof ||
            std::strcmp(file.format.data(), "epub") || std::strcmp(file.rendition.data(), saved.variant.data()) ||
            file.acquisition[0] != '/' || std::strlen(file.acquisition.data()) >= target.path.size()) {
          source->cancel();
          return false;
        }
        found = true;
        target.identity = saved.identity;
        target.version = file.version;
        target.proof = file.digest;
        std::strcpy(target.path.data(), file.acquisition.data());
      }
    }
    source->cancel();
    return complete && found && permitted();
  }
  bool open(const char* path, uint64_t, const char*, DownloadHeaders& headers) override {
    std::string_view relative(path);
    // The manifest uses API-root paths; HttpPort accepts paths relative to it.
    if (relative.substr(0, 7) != "/api/v1") return false;
    relative.remove_prefix(7);
    const auto status = http.openBinary(login, relative, DownloadJobs::MaxBytes);
    opened = true;
    headers.status = status;
    return status == 200 && permitted();  // Range refusal restarts exact bytes at zero.
  }
  int read(void* out, size_t capacity) override {
    return permitted() ? http.read(static_cast<char*>(out), capacity) : -1;
  }
  bool finish() override { return permitted() && http.finish() == 200; }
  void close() override {
    if (opened) http.close();
    opened = false;
  }
};
static_assert(sizeof(CopyPass) <= 20 * 1024);
}  // namespace
std::unique_ptr<LiveCopyCoordinator> liveCopyCoordinator() { return makeUniqueNoThrow<LiveCopies>(); }
LiveCopies::LiveCopies()
    : jobs_({"/.booksync/copy.journal", "/.booksync/copy.journal.tmp", "/.booksync/copy.journal.bak"},
            networkAdmission(), {nullptr, freeBytes, link, closed}, DownloadExecution::Borrowed) {}
bool LiveCopies::recover(DeliveryTicket owner) {
  ready_ = replaced_ = false;
  if (!networkAdmission().storageIdle()) return false;
  owner_ = owner;
  ready_ = jobs_.recoverAny(owner);
  return ready_;
}
bool LiveCopies::run(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login, const SyncWorkRequest& request,
                     storage::ScopeView scope, bool resumeOnly) {
  if (!ready_ || owner_.owner != request.owner.owner || owner_.epoch != request.owner.epoch) return false;
  if (replaced_) return true;
  const auto retained = jobs_.status(owner_).id;
  // A foreign descriptor reserves copy storage, not this account's sync
  // result. Leave it intact while the current account runs its own phases.
  if (retained && jobs_.scope() != scope) return true;
  if (resumeOnly && !retained) return true;
  // ~19 KiB bounded cursor/row/evidence scratch exceeds the task stack;
  // allocated once per admitted copy pass and reused across all catalog rows.
  CopyWorkspace<CopyPass> pass(adapter, http, login, request);
  if (!pass) {
    LOG_ERR("BSC", "Copy selection workspace unavailable");
    return false;
  }
  CopyWorkspace<Download> download(*pass);
  if (!download) {
    LOG_ERR("BSC", "Copy verifier workspace unavailable");
    return false;
  }
  auto id = jobs_.status(owner_).id;
  if (id) {
    // Another account's retained transaction is recovered locally, never sent
    // with this login. It remains pending until its own account is selected.
    if (jobs_.scope() != scope || !jobs_.resume(id, *download, owner_)) return false;
    while (jobs_.busy()) jobs_.tick(owner_);
    replaced_ = jobs_.result(id, owner_) == DeliveryResult::Ready && jobs_.retireComplete(owner_);
    return replaced_;
  }
  if (!jobs_.recover(scope, owner_)) return false;
  CopyWorkspace<storage::ProjectionStore> projection(owner_.owner, owner_.epoch, scope);
  if (!projection || !projection->recover()) {
    LOG_ERR("BSC", "Copy projection unavailable");
    return false;
  }
  CopyWorkspace<MatchBindings> bindings(scope, copyAdmitted, nullptr);
  if (!bindings) {
    LOG_ERR("BSC", "Copy evidence workspace unavailable");
    return false;
  }
  // At most one replacement per admitted sync. Remaining discoveries stay in
  // the scoped projection and are reconsidered on the existing next trigger.
  for (uint32_t i = 0; pass->permitted() && i < projection->index().count(); ++i) {
    const BookKey key{projection->index().provenance(), i};
    if (!projection->read(key, pass->row)) return false;
    pass->local.source = {};
    pass->local.path.fill(0);
    uint64_t fileId = 0;
    if (!bindings->bind(pass->row, pass->local, pass->scratch.data(), pass->scratch.size(), &fileId)) return false;
    if (!storage::valid(pass->local.source) || std::strlen(pass->local.path.data()) >= pass->spec.path.size()) continue;
    for (unsigned f = 0; f < pass->row.fileCount; ++f) {
      const auto& file = pass->row.files[f];
      char alias[24];
      std::snprintf(alias, sizeof(alias), "%llu", static_cast<unsigned long long>(fileId));
      if (std::strcmp(alias, file.alias.data()) || std::strcmp(file.format.data(), "epub") ||
          (file.rendition[0] && std::strcmp(file.rendition.data(), "original")) || !file.version[0] ||
          std::strlen(file.digest.data()) != 32)
        continue;
      // The partial protocol digest only proves the selected new bytes. The
      // full SHA-256 and preserved canonical UUIDs are linked after verification.
      const auto partial = KOReaderDocumentId::calculate(pass->local.path.data());
      if (partial.empty()) continue;
      if (!strcasecmp(partial.c_str(), file.digest.data())) continue;
      auto& spec = pass->spec;
      spec.identity = pass->local.source;
      spec.identity.revision = {};
      if (scope.server.size() >= spec.server.size() || scope.account.size() >= spec.account.size()) return false;
      std::memcpy(spec.server.data(), scope.server.data(), scope.server.size());
      std::memcpy(spec.account.data(), scope.account.data(), scope.account.size());
      spec.book = pass->row.alias;
      spec.file = file.alias;
      spec.version = file.version;
      spec.proof = file.digest;
      std::strcpy(spec.variant.data(), file.rendition.data());
      std::strcpy(spec.path.data(), pass->local.path.data());
      spec.bytes = file.bytes;
      spec.sizeKnown = file.sizeKnown;
      const storage::BindingView binding{scope, {}, spec.path.data(), pass->local.source};
      id = jobs_.start(spec, &binding, 1, *download, owner_);
      if (!id) return false;
      while (jobs_.busy()) jobs_.tick(owner_);
      return jobs_.result(id, owner_) == DeliveryResult::Ready && jobs_.retireComplete(owner_);
    }
  }
  return pass->permitted();
}
}  // namespace booksync::server
