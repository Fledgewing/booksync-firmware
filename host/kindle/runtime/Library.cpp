// SPDX-License-Identifier: GPL-3.0-or-later
#include "Library.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>
namespace booksync::posix {
namespace {
constexpr std::string_view Aad = "booksync/vault/v1/connector-slot";
bool field(std::span<const uint8_t>& bytes, std::string_view& out) {
  if (bytes.size() < 2) return false;
  size_t n = bytes[0] | size_t(bytes[1]) << 8;
  bytes = bytes.subspan(2);
  if (n > bytes.size()) return false;
  out = {reinterpret_cast<const char*>(bytes.data()), n};
  bytes = bytes.subspan(n);
  return out.find('\0') == out.npos;
}
}  // namespace
ReaderLibrary::ReaderLibrary(ReaderAdapter& a, Vault& v, int d, std::atomic<bool>& c)
    : adapter_(a), vault_(v), downloads_(d), cancel_(c) {}
ReaderLibrary::~ReaderLibrary() {
  cancel_ = true;
  if (!joinWorker()) LOG_ERR("LIBRARY", "Worker join failed");
  wipe(secret_.data(), secret_.size());
}
bool ReaderLibrary::busy() const { return state_.load() == DownloadState::Transferring; }
bool ReaderLibrary::restore() {
  size_t n = 0;
  if (!vault_.load(Aad, secret_, n)) return false;
  bool ok = n >= 2 && secret_[0] <= static_cast<uint8_t>(LoginKind::Acquisition) && secret_[1] <= 1;
  std::span<const uint8_t> bytes(secret_.data() + 2, n >= 2 ? n - 2 : 0);
  std::string_view origin, user, key;
  ok = ok && field(bytes, origin) && field(bytes, user) && field(bytes, key) && bytes.empty() &&
       key.size() <= CredentialCapture::SecretCapacity;
  CredentialCapture capture;
  std::array<char, CredentialCapture::SecretCapacity> k{};
  if (ok) {
    memcpy(k.data(), key.data(), key.size());
    ok = capture.capture(static_cast<LoginKind>(secret_[0]), origin, user, k.data(), key.size(), secret_[1]) &&
         adapter_.restoreLogin(capture).error == AuthError::None;
  }
  wipe(k.data(), k.size());
  wipe(secret_.data(), secret_.size());
  signedIn_ = ok;
  return ok;
}
AccountView ReaderLibrary::accountView() const {
  AccountView v;
  v.available = true;
  v.syncSupported = v.catalogSupported = true;
  v.syncReady = v.catalogReady = signedIn_;
  return v;
}
CommandStatus ReaderLibrary::submitAccount(AccountFormRequest, AccountEntry& input) {
  struct Clear {
    AccountEntry& e;
    ~Clear() { wipe(&e, sizeof(e)); }
  } clear{input};
  if (busy()) return CommandStatus::Unavailable;
  if (!joinWorker()) return CommandStatus::Unavailable;
  cancel_ = false;
  if (!memchr(input.server.data(), 0, input.server.size()) || !memchr(input.user.data(), 0, input.user.size()) ||
      !memchr(input.password.data(), 0, input.password.size()))
    return CommandStatus::Unavailable;
  CredentialCapture capture;
  bool ok = adapter_.prepare(input, capture) && adapter_.validate(capture);
  secret_[0] = static_cast<uint8_t>(capture.kind());
  secret_[1] = capture.derived();
  size_t at = 2;
  auto append = [&](std::string_view s) {
    if (s.size() > 65535 || at + 2 + s.size() > secret_.size()) return false;
    secret_[at++] = s.size() & 255;
    secret_[at++] = s.size() >> 8;
    memcpy(secret_.data() + at, s.data(), s.size());
    at += s.size();
    return true;
  };
  ok = ok && append(capture.origin()) && append(capture.user()) && append(capture.secret()) &&
       vault_.save(Aad, {secret_.data(), at});
  if (ok) ok = adapter_.restoreLogin(capture).error == AuthError::None;
  wipe(secret_.data(), secret_.size());
  if (ok) {
    signedIn_ = true;
    ++generation_;
    query_.clear();
    detail_ = {};
  }
  return ok ? CommandStatus::Accepted : CommandStatus::Unavailable;
}
bool ReaderLibrary::known(BookKey key) const {
  return key.provenance.generation == generation_ && key.provenance.accountEpoch == 1 && key.ordinal < query_.count;
}
bool ReaderLibrary::requestQuery(const QueryRequest& request) {
  if (!signedIn_ || busy() || !request.limit || request.limit > LibraryRows || request.offset > 10000 ||
      !memchr(request.filter.text.data(), 0, request.filter.text.size()))
    return false;
  if (!joinWorker()) return false;
  cancel_ = false;
  query_.clear();
  query_.requestId = request.requestId;
  ++generation_;
  if (!adapter_.startCatalog("BookSync")) return false;
  auto* source = adapter_.catalogSource();
  if (!source) return false;
  size_t matches = 0, scanned = 0;
  bool complete = false;
  while (scanned++ < 10000) {
    auto step = source->next(scratch_);
    if (step == CatalogStep::End) {
      complete = true;
      break;
    }
    if (step == CatalogStep::Error) break;
    if (request.filter.text[0] &&
        std::string_view(scratch_.title.data()).find(request.filter.text.data()) == std::string_view::npos)
      continue;
    if (matches++ < request.offset) continue;
    if (query_.count == request.limit) {
      query_.hasMore = true;
      complete = true;
      break;
    }
    auto index = query_.count++;
    rows_[index] = scratch_;
    auto& b = query_.entries[index].book;
    b.title = scratch_.title;
    b.key.ordinal = index;
    b.key.provenance.generation = generation_;
    b.key.provenance.accountEpoch = 1;
    b.progressKnown = scratch_.fractionKnown;
    b.progressPercent = std::clamp(scratch_.fraction * 100.0, 0.0, 100.0);
  }
  source->cancel();
  query_.availability = complete ? Availability::Ready : Availability::Unavailable;
  if (!complete) query_.count = 0;
  return complete;
}
CommandStatus ReaderLibrary::showBookDetails(BookKey key) {
  if (!known(key)) return CommandStatus::Unavailable;
  const auto& row = rows_[key.ordinal];
  detail_ = {};
  detail_.book = query_.entries[key.ordinal].book;
  detail_.availability = Availability::Ready;
  detail_.scene = DetailScene::Remote;
  detail_.canDownload = row.fileCount > 0;
  detail_.fileCount = row.fileCount;
  if (row.authorCount) detail_.author = row.authors[0];
  detail_.series = row.series;
  detail_.sequence = row.sequence;
  return CommandStatus::Accepted;
}
DetailTextSlice ReaderLibrary::detailText(DetailTextField field, uint8_t) const {
  DetailTextSlice out;
  const char* value = field == DetailTextField::Author   ? detail_.author.data()
                      : field == DetailTextField::Series ? detail_.series.data()
                                                         : "";
  std::copy_n(value, std::min(strlen(value), out.text.size() - 1), out.text.data());
  return out;
}
void ReaderLibrary::readDownloadChoices(BookKey key, DownloadChoices& out) const {
  out = {};
  if (!known(key)) return;
  const auto& row = rows_[key.ordinal];
  out.key = key;
  out.availability = Availability::Ready;
  for (unsigned i = 0; i < row.fileCount; ++i) {
    auto& c = out.rows[out.count++];
    c.ordinal = i;
    c.bytes = row.files[i].bytes;
    c.bytesKnown = row.files[i].sizeKnown;
    std::copy_n(row.files[i].format.data(), std::min(strlen(row.files[i].format.data()), c.label.size() - 1),
                c.label.data());
  }
}
CommandStatus ReaderLibrary::download(BookKey key, uint8_t choice) {
  if (!known(key) || choice >= rows_[key.ordinal].fileCount || busy()) return CommandStatus::Unavailable;
  if (!joinWorker()) return CommandStatus::Unavailable;
  cancel_ = false;
  received_ = 0;
  state_ = DownloadState::Transferring;
  if (!entropy(reinterpret_cast<uint8_t*>(&job_), sizeof(job_), nullptr) || !job_) {
    state_ = DownloadState::Failed;
    return CommandStatus::Unavailable;
  }
  // Explicit 256 KiB POSIX worker stack; no firmware task or second page buffer.
  // Check pthread failures instead of std::thread's throwing constructor.
  transferBook_ = key;
  transferChoice_ = choice;
  pthread_attr_t attributes{};
  if (pthread_attr_init(&attributes)) {
    state_ = DownloadState::Failed;
    LOG_ERR("LIBRARY", "Worker attributes unavailable");
    return CommandStatus::Unavailable;
  }
  int error = pthread_attr_setstacksize(&attributes, 256 * 1024);
  if (!error) error = pthread_create(&worker_, &attributes, transferWorker, this);
  pthread_attr_destroy(&attributes);
  if (error) {
    state_ = DownloadState::Failed;
    LOG_ERR("LIBRARY", "Worker creation failed");
    return CommandStatus::Unavailable;
  }
  workerRunning_ = true;
  return CommandStatus::Accepted;
}
bool ReaderLibrary::joinWorker() {
  if (!workerRunning_) return true;
  if (pthread_join(worker_, nullptr)) {
    LOG_ERR("LIBRARY", "Worker join failed");
    return false;
  }
  workerRunning_ = false;
  return true;
}
void* ReaderLibrary::transferWorker(void* raw) {
  auto& library = *static_cast<ReaderLibrary*>(raw);
  const auto leaf = "book-" + std::to_string(library.job_) + ".epub";
  bool ok = library.adapter_.transfer(library.rows_[library.transferBook_.ordinal], library.transferChoice_,
                                      library.downloads_, leaf, library.received_);
  library.state_ = ok                       ? DownloadState::Complete
                   : library.cancel_.load() ? DownloadState::Canceled
                                            : DownloadState::Failed;
  return nullptr;
}
DownloadStatus ReaderLibrary::downloadStatus(uint64_t id) const {
  DownloadStatus out;
  if (id != job_) return out;
  out.id = job_;
  out.received = received_;
  out.state = state_;
  out.error = out.state == DownloadState::Failed ? DownloadError::Connection : DownloadError::None;
  return out;
}
CommandStatus ReaderLibrary::cancelDownload(uint64_t id) {
  if (id != job_ || !busy()) return CommandStatus::Unavailable;
  cancel_ = true;
  return CommandStatus::Accepted;
}
}  // namespace booksync::posix
