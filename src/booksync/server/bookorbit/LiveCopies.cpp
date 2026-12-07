// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveCopies.h"

#include <KOReaderDocumentId.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "BookAuthority.h"
#include "CopyWorkspace.h"
#include "Download.h"
#include "MatchBindings.h"
#include "SyncScopes.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/services/RefreshProgress.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RefreshControl.h"
#include "booksync/system/NetworkPhase.h"
namespace booksync::server {
namespace {
bool copyAdmitted(void*) { return networkAdmission().permitted(); }
bool localIdle(void*) { return !networkAdmission().busy(); }
bool localClosed(void*, const char* path) { return bookFileClosed(path); }
bool closed(void*, const char*) { return !networkAdmission().isReading(); }
uint64_t freeBytes(void*) {
  const auto total = Storage.totalBytes(), used = Storage.usedBytes();
  return total >= used ? total - used : 0;
}
bool link(void* raw, const DownloadSpec& spec) {
  CopyWorkspace<MatchBindings> binding(storage::ScopeView{spec.server.data(), spec.account.data()}, copyAdmitted,
                                       nullptr);
  auto scratch = copyScratch();
  if (!binding || !scratch) {
    LOG_ERR("BSC", "Copy link workspace unavailable");
    return false;
  }
  return raw && *static_cast<bool*>(raw) ? binding->acquired(spec, reinterpret_cast<char*>(scratch.get()), 6000)
                                         : binding->replaced(spec, reinterpret_cast<char*>(scratch.get()), 6000);
}
struct CopyData {
  CatalogRow row{};
  storage::IndexRecord local{};
  std::array<char, 6000> scratch{};
};
struct CopyPass : DownloadTransport {
  LiveAdapter& adapter;
  HttpPort& http;
  const HttpLogin& login;
  const SyncWorkRequest& request;
  CatalogRow& row;
  storage::IndexRecord& local;
  DownloadSpec spec{};
  std::span<char> scratch;
  bool opened = false;
  DownloadError failure = DownloadError::Unavailable;
  DownloadError error() const override {
    return http.resourceFailure()                                            ? DownloadError::Memory
           : failure == DownloadError::Unavailable && !http.requestStarted() ? DownloadError::Busy
                                                                             : failure;
  }
  __attribute__((noinline)) CopyPass(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                                     const SyncWorkRequest& request, CatalogRow& row, storage::IndexRecord& local,
                                     std::span<char> scratch)
      : adapter(adapter), http(http), login(login), request(request), row(row), local(local), scratch(scratch) {}
  bool permitted() const { return request.permitted && request.permitted(); }
  bool copiedRows(uint32_t rows, uint32_t total) {
    if (!request.progress) return true;
    const auto previous = request.progress->read().percent;
    request.progress->copySample(rows, total, request.millis ? request.millis() : 0);
    const auto percent = request.progress->read().percent;
    // Persist only an actual percentage advance, never a record-by-record
    // recovery-file read/write while walking a large local projection.
    return percent <= previous || storage::RefreshControl::progress(percent);
  }
  bool resolve(const DownloadSpec& saved, DownloadTarget& target) override {
    if (!permitted()) return false;
    if (!adapter.startCatalog(request.device)) {
      failure = adapter.sessionError() == AuthError::Unauthorized ? DownloadError::Authentication
                                                                  : DownloadError::Unavailable;
      return false;
    }
    auto* source = adapter.catalogSource();
    bool found = false, complete = false;
    while (permitted()) {
      const auto step = source->next(row);
      if (step == CatalogStep::End) {
        complete = true;
        break;
      }
      if (step == CatalogStep::Error) {
        failure = source->error() == CatalogError::PermissionLost ? DownloadError::Authentication
                                                                  : DownloadError::Unavailable;
        break;
      }
      if (row.alias != saved.book) continue;
      for (unsigned i = 0; i < row.fileCount; ++i) {
        const auto& file = row.files[i];
        if (file.alias != saved.file) continue;
        if (found || file.version != saved.version || file.digest != saved.proof ||
            std::strcmp(file.format.data(), "epub") || std::strcmp(file.rendition.data(), saved.variant.data()) ||
            file.acquisition[0] != '/' || std::strlen(file.acquisition.data()) >= target.path.size()) {
          failure = DownloadError::Edition;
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
    if (complete && !found) failure = DownloadError::Edition;
    return complete && found && permitted();
  }
  bool open(const char* path, uint64_t, const char*, DownloadHeaders& headers) override {
    std::string_view relative(path);
    // The manifest uses API-root paths; HttpPort accepts paths relative to it.
    if (relative.substr(0, 7) != "/api/v1") return false;
    relative.remove_prefix(7);
    const auto status = http.openBinary(login, relative, DownloadJobs::MaxBytes);
    opened = true;
    failure = status == 401 || status == 403 ? DownloadError::Authentication : DownloadError::Unavailable;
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
struct OwnedCopyPass final : private CopyData, CopyPass {
  using CopyPass::local;
  using CopyPass::row;
  using CopyPass::scratch;
  OwnedCopyPass(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login, const SyncWorkRequest& request)
      : CopyPass(adapter, http, login, request, CopyData::row, CopyData::local, CopyData::scratch) {}
};
static_assert(sizeof(OwnedCopyPass) <= 20 * 1024);
static_assert(sizeof(CopyPass) <= 2 * 1024);
}  // namespace
std::unique_ptr<LiveCopyCoordinator> liveCopyCoordinator() { return makeUniqueNoThrow<LiveCopies>(); }
LiveCopies::LiveCopies()
    : jobs_({"/.booksync/copy.journal", "/.booksync/copy.journal.tmp", "/.booksync/copy.journal.bak"},
            networkAdmission(), {&acquisition_, freeBytes, link, closed}, DownloadExecution::Borrowed) {}
bool LiveCopies::recover(DeliveryTicket owner) {
  if (ready_ && owner.owner == owner_.owner && owner.epoch == owner_.epoch && networkAdmission().storageIdle()) {
    replaced_ = false;
    return true;  // Preserve the live native job handle used by explicit Resume.
  }
  ready_ = replaced_ = false;
  if (!networkAdmission().storageIdle()) return false;
  owner_ = owner;
  ready_ = jobs_.recoverAny(owner);
  acquisition_ = jobs_.firstAcquisition();
  return ready_;
}
bool LiveCopies::run(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login, const SyncWorkRequest& request,
                     storage::ScopeView scope, bool resumeOnly) {
  return runImpl(adapter, http, login, request, scope, resumeOnly, nullptr);
}
bool LiveCopies::runBorrowed(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                             const SyncWorkRequest& request, storage::ScopeView scope, bool resumeOnly,
                             CopyBorrow& borrow) {
  return runImpl(adapter, http, login, request, scope, resumeOnly, &borrow);
}
bool LiveCopies::runImpl(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login, const SyncWorkRequest& request,
                         storage::ScopeView scope, bool resumeOnly, CopyBorrow* borrow) {
  acquisition_ = jobs_.firstAcquisition();
  if (!ready_ || owner_.owner != request.owner.owner || owner_.epoch != request.owner.epoch) return false;
  if (replaced_) return true;
  const auto retained = jobs_.status(owner_).id;
  // A foreign descriptor reserves copy storage, not this account's sync
  // result. Leave it intact while the current account runs its own phases.
  if (retained && jobs_.scope() != scope) return true;
  if (resumeOnly && !retained) return true;
  if (borrow &&
      (!borrow->projection.accepts(scope) || !borrow->projection.matches(owner_) || !borrow->bindings.accepts(scope) ||
       borrow->scratch.size() < SyncOwner::ScratchBytes || !borrow->scratch.data())) {
    LOG_ERR("BSC", "Borrowed copy workspace scope or capacity invalid");
    return false;
  }
  // No verified local binding means no automatic replacement candidate.
  // Explicit/pending acquisitions above still execute even on an empty card.
  // The hint is scoped, complete directory evidence rebuilt by catalog(); an
  // uncertain directory or a receipt mutation never authorizes this shortcut.
  if (!retained && borrow && borrow->bindings.registryKnownEmpty()) {
    if (!request.permitted || !request.permitted() || !jobs_.recover(scope, owner_)) return false;
    if (request.progress) {
      const auto total = borrow->projection.index().count();
      request.progress->copySample(total, total, request.millis ? request.millis() : 0);
    }
    return request.permitted();
  }
  // Sync already owns this row and evidence scratch. Standalone copy execution
  // reserves the bounded 17 KiB payload once; never put it on the task stack.
  CopyWorkspace<CopyData> owned;
  if (!borrow && !owned.init()) {
    LOG_ERR("BSC", "Copy row workspace unavailable");
    return false;
  }
  CopyWorkspace<CopyPass> pass(adapter, http, login, request, borrow ? borrow->row : owned->row,
                               borrow ? borrow->record : owned->local,
                               borrow ? borrow->scratch : std::span<char>(owned->scratch));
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
    if (replaced_) bindingsChanged_ = true;
    return replaced_;
  }
  if (!jobs_.recover(scope, owner_)) return false;
  CopyWorkspace<storage::ProjectionStore> ownedProjection;
  if (!borrow) ownedProjection.init(owner_.owner, owner_.epoch, scope);
  auto* projection = borrow ? &borrow->projection : ownedProjection.get();
  if (!projection || (borrow ? !projection->index().ready() : !projection->recover())) {
    LOG_ERR("BSC", "Copy projection unavailable");
    return false;
  }
  CopyWorkspace<MatchBindings> ownedBindings;
  if (!borrow) ownedBindings.init(scope, copyAdmitted, nullptr);
  auto* bindings = borrow ? &borrow->bindings : ownedBindings.get();
  if (!bindings) {
    LOG_ERR("BSC", "Copy evidence workspace unavailable");
    return false;
  }
  // At most one replacement per admitted sync. Remaining discoveries stay in
  // the scoped projection and are reconsidered on the existing next trigger.
  const auto total = projection->index().count();
  uint32_t i = 0;
  for (; pass->permitted() && i < total; ++i) {
    // i counts rows already completed, including rows with no local copy.
    if (!pass->copiedRows(i, total)) return false;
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
      const bool completed = jobs_.result(id, owner_) == DeliveryResult::Ready && jobs_.retireComplete(owner_);
      if (completed) bindingsChanged_ = true;
      return completed;
    }
  }
  return pass->permitted() && i == total && pass->copiedRows(i, total);
}
bool LiveCopies::recovered(storage::ScopeView scope, const CatalogRow& row, DownloadStatus& out,
                           uint8_t& ordinal) const {
  if (!ready_ || !networkAdmission().storageIdle() || !jobs_.firstAcquisition() || jobs_.scope() != scope ||
      jobs_.selection().book != row.alias)
    return false;
  for (unsigned i = 0; i < row.fileCount && i < row.files.size(); ++i) {
    if (row.files[i].alias != jobs_.selection().file) continue;
    out = jobs_.status(owner_);
    ordinal = i;
    return out.id != 0;
  }
  return false;
}
bool LiveCopies::reservesFile(const char* path) const {
  if (!ready_) return true;  // Unknown/corrupt retained job cannot authorize removal.
  const auto status = jobs_.status(owner_);
  return path && status.id && status.state != DownloadState::Complete && status.state != DownloadState::Missing &&
         !std::strcmp(path, jobs_.selection().path.data());
}
bool LiveCopies::claim(storage::ScopeView scope, const CatalogRow& row, storage::IndexRecord& out) {
  if (!bookWriterIdle()) return false;
  struct Workspace {
    MatchBindings bindings;
    DownloadSpec spec;
    std::array<char, 6000> scratch{};
    explicit Workspace(storage::ScopeView scope) : bindings(scope, localIdle, nullptr, localClosed) {}
  };
  auto work = makeUniqueNoThrow<Workspace>(scope);
  if (!work) {
    LOG_ERR("BSRM", "Local copy claim workspace unavailable");
    return false;
  }
  out = {};
  bool found = false;
  for (unsigned i = 0; i < row.fileCount && i < row.files.size(); ++i) {
    const auto match = work->bindings.retainedCopyClaim(row, row.files[i].alias.data(), work->spec,
                                                        work->scratch.data(), work->scratch.size(), true);
    if (match == storage::MatchStatus::Missing) continue;
    if (match != storage::MatchStatus::Unique ||
        (found && (std::strcmp(out.path.data(), work->spec.path.data()) || out.source != work->spec.identity)))
      return false;
    std::snprintf(out.path.data(), out.path.size(), "%s", work->spec.path.data());
    out.source = work->spec.identity;
    found = true;
  }
  return found && out.path[0] && storage::valid(out.source);
}
bool LiveCopies::resolve(storage::ScopeView scope, const CatalogRow& row, storage::IndexRecord& out) {
  if (networkAdmission().busy()) return false;
  // Cold exact-book open lookup, not paint or a scan. Receipt/fingerprint
  // workspace cannot fit on the task stack; both checked buffers retire here.
  auto bindings = makeUniqueNoThrow<MatchBindings>(scope, localIdle, nullptr, localClosed);
  auto scratch = makeUniqueNoThrow<char[]>(6000);
  if (!bindings || !scratch) {
    LOG_ERR("BSA", "Local copy resolver unavailable");
    return false;
  }
  return bindings->bind(row, out, scratch.get(), 6000) && storage::valid(out.source) && out.path[0];
}
DownloadStatus LiveCopies::acquire(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login,
                                   const SyncWorkRequest& request, const AcquisitionRequest& selection,
                                   AcquisitionObserver observer) {
  const auto failed = [](DownloadError error) { return DownloadStatus{0, 1, 0, 0, DownloadState::Failed, error}; };
  const storage::ScopeView scope{selection.server.data(), selection.account.data()};
  struct ScopeCheck {
    storage::Revision lookup{};
    SyncScope actual{};
    std::array<std::array<char, 192>, 3> paths{};
    SyncScopes authority{{paths[0].data(), paths[1].data(), paths[2].data()}};
    std::array<char, 65> key{};
  };
  static_assert(sizeof(ScopeCheck) <= 1024);
  // Bounded account routing workspace exceeds the task-frame policy.
  auto check = makeUniqueNoThrow<ScopeCheck>();
  if (!check) {
    LOG_ERR("BSA", "Acquisition scope workspace unavailable");
    return failed(DownloadError::Unavailable);
  }
  if (!storage::SourceFile::lookupDigest({"BookSync sync connector v1", login.origin.data(), login.user.data()},
                                         check->lookup))
    return failed(DownloadError::Unavailable);
  // Reuse the existing cold allocation: authority/key need not occupy the
  // worker's bounded stack frame. No extra allocation or per-tick churn.
  auto& key = check->key;
  static constexpr char hex[] = "0123456789abcdef";
  for (unsigned i = 0; i < 32; ++i) {
    key[2 * i] = hex[check->lookup.bytes[i] >> 4];
    key[2 * i + 1] = hex[check->lookup.bytes[i] & 15];
  }
  std::snprintf(check->paths[0].data(), check->paths[0].size(), "/.booksync/scope-%s.authority", key.data());
  for (unsigned i = 1; i < 3; ++i)
    std::snprintf(check->paths[i].data(), check->paths[i].size(), "%s%s", check->paths[0].data(),
                  i == 1 ? ".tmp" : ".bak");
  if (!check->authority.select(check->lookup.bytes, request.entropy, request.context, check->actual) ||
      check->actual.scopeTokens() != scope)
    return failed(DownloadError::Invalid);
  if (observer.cancel && observer.cancel(observer.context)) {
    const auto retained = jobs_.status(owner_);
    if (ready_ && jobs_.scope() == scope && selection.action == AcquisitionAction::Resume &&
        selection.job == retained.id) {
      jobs_.cancel(retained.id, owner_);
      return jobs_.status(owner_);
    }
    return {0, 1, 0, 0, DownloadState::Canceled};
  }
  if (request.connect && !request.connect()) return failed(DownloadError::Connection);
  if (observer.cancel && observer.cancel(observer.context)) return {0, 1, 0, 0, DownloadState::Canceled};
  if (selection.action == AcquisitionAction::Connect) return {0, 1, 0, 0, DownloadState::Complete};
  if (!ready_ || owner_.owner != request.owner.owner || owner_.epoch != request.owner.epoch ||
      (jobs_.status(owner_).id && jobs_.scope() != scope))
    return failed(DownloadError::Busy);
  acquisition_ = true;
  // CopyPass, Download and ProjectionStore total <32 KiB. One fallible cold
  // worker workspace per admitted run; never placed on the 6 KiB task stack.
  auto pass = makeUniqueNoThrow<OwnedCopyPass>(adapter, http, login, request);
  if (!pass) {
    LOG_ERR("BSA", "Acquisition cursor unavailable");
    return failed(DownloadError::Unavailable);
  }
  auto download = makeUniqueNoThrow<Download>(*pass);
  if (!download) {
    LOG_ERR("BSA", "Acquisition verifier unavailable");
    return failed(DownloadError::Unavailable);
  }
  auto id = jobs_.status(owner_).id;
  if (selection.action == AcquisitionAction::Resume && jobs_.status(owner_).state != DownloadState::Canceled) {
    if (!selection.job || selection.job != id || !jobs_.resume(id, *download, owner_))
      return failed(DownloadError::Invalid);
  } else {
    if (id && jobs_.status(owner_).state == DownloadState::Complete) {
      if (!jobs_.retireComplete(owner_)) return failed(DownloadError::StorageFailure);
      id = 0;
    }
    if ((!id || jobs_.status(owner_).state == DownloadState::Missing) && !jobs_.recover(scope, owner_))
      return failed(DownloadError::StorageFailure);
    auto projection = makeUniqueNoThrow<storage::ProjectionStore>(owner_.owner, owner_.epoch, scope);
    if (!projection) {
      LOG_ERR("BSA", "Acquisition projection unavailable");
      return failed(DownloadError::Unavailable);
    }
    if (!projection->recover() || !projection->read(selection.book, pass->row) ||
        selection.ordinal >= pass->row.fileCount || selection.ordinal >= pass->row.files.size())
      return failed(DownloadError::Invalid);
    const auto& selectedFile = pass->row.files[selection.ordinal];
    if (id && jobs_.status(owner_).state != DownloadState::Complete &&
        jobs_.status(owner_).state != DownloadState::Canceled) {
      const auto& retained = jobs_.selection();
      if (retained.book != pass->row.alias || retained.file != selectedFile.alias ||
          retained.version != selectedFile.version || retained.proof != selectedFile.digest)
        return failed(DownloadError::Busy);
      if (!jobs_.resume(id, *download, owner_)) return jobs_.status(owner_);
      while (jobs_.busy()) {
        if (observer.cancel && observer.cancel(observer.context)) jobs_.cancel(id, owner_);
        jobs_.tick(owner_);
        if (observer.publish) observer.publish(observer.context, jobs_.status(owner_));
      }
      return jobs_.status(owner_);
    }
    // Existing exact linked copies are reused without another artifact. Reuse
    // the pass's 6 KiB scratch; receipt metadata is too large for the task stack.
    auto bindings = makeUniqueNoThrow<MatchBindings>(scope, copyAdmitted, nullptr);
    if (!bindings) {
      LOG_ERR("BSA", "Acquisition binding workspace unavailable");
      return failed(DownloadError::Unavailable);
    }
    if (!bindings->bind(pass->row, pass->local, pass->scratch.data(), pass->scratch.size()))
      return failed(DownloadError::StorageFailure);
    if (storage::valid(pass->local.source)) return {0, 1, 0, 0, DownloadState::Complete};
    const auto retained = bindings->retainedCopyClaim(pass->row, selectedFile.alias.data(), pass->spec,
                                                      pass->scratch.data(), pass->scratch.size());
    if (retained != storage::MatchStatus::Missing && retained != storage::MatchStatus::Unique)
      return failed(DownloadError::Invalid);
    bindings.reset();
    const auto& file = pass->row.files[selection.ordinal];
    if (std::strcmp(file.format.data(), "epub") ||
        (file.rendition[0] && std::strcmp(file.rendition.data(), "original")) || !file.version[0] ||
        std::strlen(file.digest.data()) != 32 || !request.entropy || scope.server.size() >= pass->spec.server.size() ||
        scope.account.size() >= pass->spec.account.size())
      return failed(DownloadError::Invalid);
    auto& spec = pass->spec;
    // UUIDs are independent entropy, never backend aliases/path/hash. The job
    // durably freezes them before any byte acquisition; retries retain them.
    if (retained == storage::MatchStatus::Missing) {
      // Shared pre-edition authority keeps status-first and acquisition-first
      // actions on the same Book UUID. Only the edition is issued here.
      auto authority = makeUniqueNoThrow<BookAuthority>();
      if (!authority ||
          !authority->resolve(scope, pass->row.alias.data(), spec.identity.book, pass->scratch.data(),
                              pass->scratch.size()) ||
          !request.entropy(spec.identity.edition.bytes.data(), 16, request.context))
        return failed(DownloadError::Unavailable);
      spec.identity.edition.bytes[6] = (spec.identity.edition.bytes[6] & 15) | 64;
      spec.identity.edition.bytes[8] = (spec.identity.edition.bytes[8] & 63) | 128;
      if (spec.identity.book.bytes == spec.identity.edition.bytes) return failed(DownloadError::Unavailable);
    }
    std::memcpy(spec.server.data(), scope.server.data(), scope.server.size());
    std::memcpy(spec.account.data(), scope.account.data(), scope.account.size());
    spec.book = pass->row.alias;
    spec.file = file.alias;
    spec.version = file.version;
    spec.proof = file.digest;
    std::strcpy(spec.variant.data(), file.rendition.data());
    spec.bytes = file.bytes;
    spec.sizeKnown = file.sizeKnown;
    char edition[33]{};
    constexpr char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 16; ++i) {
      edition[2 * i] = digits[spec.identity.edition.bytes[i] >> 4];
      edition[2 * i + 1] = digits[spec.identity.edition.bytes[i] & 15];
    }
    if (!Storage.exists("/Books") && !Storage.mkdir("/Books")) return failed(DownloadError::StorageFailure);
    if (retained == storage::MatchStatus::Missing)
      std::snprintf(spec.path.data(), spec.path.size(), "/Books/book-%s.epub", edition);
    id = jobs_.acquire(spec, *download, owner_);
    if (!id) return failed(DownloadError::Unavailable);
  }
  while (jobs_.busy()) {
    if (observer.cancel && observer.cancel(observer.context)) jobs_.cancel(id, owner_);
    jobs_.tick(owner_);
    if (observer.publish) observer.publish(observer.context, jobs_.status(owner_));
  }
  return jobs_.status(owner_);
}
}  // namespace booksync::server
