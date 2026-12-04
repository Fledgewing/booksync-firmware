// SPDX-License-Identifier: GPL-3.0-or-later
#include "Library.h"

#include <Logging.h>
#include <Memory.h>
#include <unistd.h>
#include <wolfssl/wolfcrypt/sha256.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "booksync/storage/SourceFile.h"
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
  if (job_ && recoveredError_ == DownloadError::None) {
    if (state_.load() == DownloadState::Canceled && !userCanceled_) state_ = DownloadState::Paused;
    if (!persistTransfer()) LOG_ERR("LIBRARY", "Transfer state remains unconfirmed");
  }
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
         adapter_.restoreLogin(capture).error == AuthError::None && setScope(capture);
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
  v.signedIn = signedIn_;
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
  if (ok) {
    signedIn_ = false;
    ok = adapter_.restoreLogin(capture).error == AuthError::None && setScope(capture);
  }
  wipe(secret_.data(), secret_.size());
  if (ok) {
    signedIn_ = true;
    query_.clear();
    detail_ = {};
  }
  return ok ? CommandStatus::Accepted : CommandStatus::Unavailable;
}
bool ReaderLibrary::setScope(const CredentialCapture& c) {
  // Neutral credential authority fingerprint; never expose an address or user.
  if (adapter_.authority().empty()) return false;
  wc_Sha256 sha{};
  std::array<uint8_t, 32> digest{};
  if (wc_InitSha256(&sha)) return false;
  bool ok = true;
  for (auto field : {adapter_.authority(), c.origin(), c.user()}) {
    uint32_t n = field.size();
    uint8_t length[4] = {uint8_t(n), uint8_t(n >> 8), uint8_t(n >> 16), uint8_t(n >> 24)};
    ok = ok && !wc_Sha256Update(&sha, length, 4) &&
         !wc_Sha256Update(&sha, reinterpret_cast<const uint8_t*>(field.data()), field.size());
  }
  ok = ok && !wc_Sha256Final(&sha, digest.data());
  wc_Sha256Free(&sha);
  if (!ok) return false;
  static constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < digest.size(); ++i) {
    owner_[2 * i] = hex[digest[i] >> 4];
    owner_[2 * i + 1] = hex[digest[i] & 15];
  }
  queries_.reset();
  querySource_.reset();
  catalog_.reset();
  // Host-only service workspaces (~64 KiB) outlive borrowed query source rows.
  catalog_ = makeUniqueNoThrow<storage::ProjectionStore>(1, 1, storage::ScopeView{"reader-sync-v1", owner_.data()});
  if (!catalog_ || !Storage.mkdir("/.booksync") || !catalog_->recover()) {
    LOG_ERR("LIBRARY", "Catalog recovery failed");
    return false;
  }
  querySource_ = makeUniqueNoThrow<StoredQuerySource>(*catalog_);
  if (querySource_) {
    QuerySource source{this,
                       [](void* raw) {
                         auto& self = *static_cast<ReaderLibrary*>(raw);
                         auto base = self.querySource_->source();
                         auto state = base.state(base.context);
                         state.fields |= self.adapter_.catalogQueryFields() | queryField(QueryField::Match) |
                                         queryField(QueryField::SeriesPosition);
                         if (!self.copiesHealthy_) state.fields &= ~queryField(QueryField::Device);
                         return state;
                       },
                       [](void* raw, BookKey key, QueryRecord& record) {
                         auto& self = *static_cast<ReaderLibrary*>(raw);
                         auto base = self.querySource_->source();
                         if (!base.read(base.context, key, record)) return false;
                         // The basic saved source has no remote relevance score;
                         // all token matches tie and keep stable catalog order.
                         record.matchKnown = true;
                         record.match = 0;
                         auto local = self.localPath(key);
                         char* end = nullptr;
                         auto position = strtod(self.scratch_.sequence.data(), &end);
                         record.seriesPositionKnown =
                             end != self.scratch_.sequence.data() && *end == 0 && std::isfinite(position);
                         record.seriesPosition = position;
                         if (record.seriesCount) {
                           record.seriesPositions[0] = position;
                           record.seriesPositionsKnown[0] = record.seriesPositionKnown;
                         }
                         record.onDevice = !self.copiesHealthy_ ? QueryTruth::Unknown
                                           : local.empty()      ? QueryTruth::No
                                                                : QueryTruth::Yes;
                         return true;
                       }};
    queries_ = makeUniqueNoThrow<Queries>(source);
  }
  if (!queries_) {
    LOG_ERR("LIBRARY", "Query workspace allocation failed");
    return false;
  }
  copiesHealthy_ = true;
  return recoverTransfer();
}
bool ReaderLibrary::recoverTransfer() {
  transferRecord_ = 0;
  job_ = 0;
  state_ = DownloadState::Missing;
  persistedState_ = DownloadState::Missing;
  recoveredError_ = DownloadError::None;
  userCanceled_ = false;
  int n = snprintf(transferPaths_[0].data(), transferPaths_[0].size(), "/.booksync/transfer-v1-%s", owner_.data());
  if (n <= 0 || size_t(n) + 4 >= transferPaths_[0].size()) return false;
  for (size_t i = 1; i < 3; ++i) {
    memcpy(transferPaths_[i].data(), transferPaths_[0].data(), n);
    memcpy(transferPaths_[i].data() + n, i == 1 ? ".tmp" : ".bak", 5);
  }
  if (transferJournal_.recover() != storage::JournalResult::Ok || transferJournal_.pending() > 1) return false;
  uint64_t id = 0;
  auto found = transferJournal_.next("reader-transfer-v1", owner_.data(), 0, id);
  if (found == storage::JournalResult::NotFound) return true;
  if (found != storage::JournalResult::Ok) return false;
  storage::JournalEntry entry;
  if (transferJournal_.read(id, entry, copyScratch_.data(), copyScratch_.size()) != storage::JournalResult::Ok ||
      entry.document != "selected" || entry.payload != "KDL1" || entry.checkpoint.size() > transferBytes_.size())
    return false;
  transferRecord_ = id;
  if (entry.checkpoint.empty()) return true;
  memcpy(transferBytes_.data(), entry.checkpoint.data(), entry.checkpoint.size());
  std::string_view bytes(transferBytes_.data(), entry.checkpoint.size());
  size_t at = 0;
  bool ok = true;
  auto number = [&](unsigned size) {
    uint64_t result = 0;
    if (at + size > bytes.size()) {
      ok = false;
      return result;
    }
    for (unsigned i = 0; i < size; ++i) result |= uint64_t(uint8_t(bytes[at++])) << (8 * i);
    return result;
  };
  job_ = number(8);
  auto state = number(1);
  auto received = number(8);
  auto fileBytes = number(8);
  auto known = number(1);
  auto canceled = number(1);
  std::array<std::string_view, 8> text{};
  for (auto& field : text) {
    size_t size = number(2);
    if (!ok || at + size > bytes.size()) return false;
    field = bytes.substr(at, size);
    at += size;
    if (field.find('\0') != field.npos) return false;
  }
  if (!ok || at != bytes.size() || !job_ || state > unsigned(DownloadState::Failed) || known > 1 || canceled > 1 ||
      text[6] != managedRoot_ || text[7].empty() || text[7].size() > 128 ||
      text[7].find_first_of("/\\") != text[7].npos)
    return false;
  destination_ = text[7];
  received_ = received;
  state_ = DownloadState::Paused;
  persistedState_ = static_cast<DownloadState>(state);
  bool matched = false;
  if (catalogReady())
    for (uint32_t ordinal = 0; ordinal < catalog_->index().count(); ++ordinal) {
      BookKey key{catalog_->index().provenance(), ordinal};
      if (!catalog_->read(key, transferRow_)) return false;
      if (text[0] != transferRow_.alias.data()) continue;
      for (unsigned i = 0; i < transferRow_.fileCount; ++i) {
        const auto& file = transferRow_.files[i];
        if (text[1] == file.alias.data() && text[2] == file.version.data() && text[3] == file.digest.data() &&
            text[4] == file.rendition.data() && text[5] == file.format.data() && file.bytes == fileBytes &&
            file.sizeKnown == bool(known)) {
          transferBook_ = key;
          transferChoice_ = i;
          matched = true;
          break;
        }
      }
      break;
    }
  if (!matched) {
    state_ = DownloadState::Failed;
    recoveredError_ = DownloadError::Edition;
    return true;
  }
  if (adapter_.verifyTransfer(transferRow_, transferChoice_, downloads_, destination_)) {
    if (fsync(downloads_) == 0) state_ = DownloadState::Complete;
  } else if (canceled || state == unsigned(DownloadState::Canceled)) {
    state_ = DownloadState::Canceled;
    userCanceled_ = true;
  }
  return true;
}
bool ReaderLibrary::persistTransfer() const {
  if (recoveredError_ != DownloadError::None) return false;
  if (!job_ || !transferRecord_) return !job_;
  if (transferJournal_.recover() != storage::JournalResult::Ok) return false;
  const auto capturedState = state_.load();
  const auto& file = transferRow_.files[transferChoice_];
  size_t at = 0;
  bool ok = true;
  auto number = [&](uint64_t value, unsigned size) {
    if (at + size > transferBytes_.size()) {
      ok = false;
      return;
    }
    while (size--) {
      transferBytes_[at++] = char(value);
      value >>= 8;
    }
  };
  auto text = [&](std::string_view value) {
    if (value.size() > 65535 || at + 2 + value.size() > transferBytes_.size()) {
      ok = false;
      return;
    }
    number(value.size(), 2);
    memcpy(transferBytes_.data() + at, value.data(), value.size());
    at += value.size();
  };
  number(job_, 8);
  number(unsigned(capturedState), 1);
  number(received_.load(), 8);
  number(file.bytes, 8);
  number(file.sizeKnown, 1);
  number(userCanceled_, 1);
  for (auto value : {std::string_view(transferRow_.alias.data()), std::string_view(file.alias.data()),
                     std::string_view(file.version.data()), std::string_view(file.digest.data()),
                     std::string_view(file.rendition.data()), std::string_view(file.format.data()),
                     std::string_view(managedRoot_), std::string_view(destination_)})
    text(value);
  if (!ok || transferJournal_.checkpoint(transferRecord_, {transferBytes_.data(), at}) != storage::JournalResult::Ok)
    return false;
  persistedState_ = capturedState;
  return true;
}
bool ReaderLibrary::signOut() {
  static constexpr uint8_t SignedOut[] = {0xff, 'S', 'O', 1};
  if (busy() || !joinWorker() || !vault_.save(Aad, SignedOut)) return false;
  adapter_.clearLogin();
  signedIn_ = false;
  queries_.reset();
  querySource_.reset();
  catalog_.reset();
  owner_.fill(0);
  query_.clear();
  detail_ = {};
  return true;
}
bool ReaderLibrary::known(BookKey key) const {
  return catalog_ && catalog_->index().ready() && key.provenance == catalog_->index().provenance() &&
         key.ordinal < catalog_->index().count();
}
bool ReaderLibrary::catalogRow(BookKey key, CatalogRow& row) { return known(key) && catalog_->read(key, row); }
bool ReaderLibrary::refreshCatalog() {
  if (!signedIn_ || !catalog_ || busy() || !joinWorker()) return false;
  cancel_ = false;
  if (!adapter_.startCatalog("BookSync")) return false;
  auto* source = adapter_.catalogSource();
  if (!source || !catalog_->begin()) {
    if (source) source->cancel();
    return false;
  }
  bool complete = false;
  for (uint32_t n = 0; n <= storage::Index::MaxBooks; ++n) {
    auto step = source->next(scratch_);
    if (step == CatalogStep::End) {
      complete = true;
      break;
    }
    if (step != CatalogStep::Record || n == storage::Index::MaxBooks) break;
    indexRow_ = {};
    indexRow_.title = scratch_.title;
    if (!catalog_->append(scratch_, indexRow_)) break;
  }
  auto totals = source->totals();
  source->cancel();
  if (!complete || !catalog_->commit(totals)) {
    catalog_->cancel();
    return false;
  }
  if (job_)
    for (uint32_t i = 0; i < catalog_->index().count(); ++i) {
      BookKey key{catalog_->index().provenance(), i};
      if (!catalog_->read(key, scratch_)) return false;
      if (scratch_.alias == transferRow_.alias) {
        transferBook_ = key;
        break;
      }
    }
  return true;
}
bool ReaderLibrary::requestQuery(const QueryRequest& request) {
  if (!signedIn_ || busy() || !queries_ || (!catalogReady() && !refreshCatalog())) return false;
  query_.clear();
  if (!queries_->start(request)) return false;
  while (queries_->busy())
    if (!queries_->tick()) break;
  queries_->copyResult(query_);
  if (query_.availability != Availability::Ready) return false;
  for (unsigned i = 0; i < query_.count; ++i) {
    if (!catalog_->read(query_.entries[i].book.key, scratch_)) return false;
    auto& book = query_.entries[i].book;
    book.progressKnown = scratch_.fractionKnown;
    book.progressPercent = std::clamp(scratch_.fraction * 100.0, 0.0, 100.0);
  }
  return true;
}
bool ReaderLibrary::copyRegistry(std::string_view alias) const {
  storage::Revision digest;
  if (!storage::SourceFile::lookupDigest({"reader-copy-v1", owner(), alias}, digest)) {
    copiesHealthy_ = false;
    return false;
  }
  char key[65]{};
  static constexpr char Hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 32; ++i) {
    key[i * 2] = Hex[digest.bytes[i] >> 4];
    key[i * 2 + 1] = Hex[digest.bytes[i] & 15];
  }
  int n = snprintf(copyPaths_[0].data(), copyPaths_[0].size(), "/.booksync/copy-v1-%s", key);
  if (n <= 0 || size_t(n) + 4 >= copyPaths_[0].size()) {
    copiesHealthy_ = false;
    return false;
  }
  for (size_t i = 1; i < 3; ++i) {
    memcpy(copyPaths_[i].data(), copyPaths_[0].data(), n);
    memcpy(copyPaths_[i].data() + n, i == 1 ? ".tmp" : ".bak", 5);
  }
  if (copies_.recover() != storage::JournalResult::Ok) {
    copiesHealthy_ = false;
    return false;
  }
  return true;
}
bool ReaderLibrary::rememberCopy(BookKey key, std::string_view path, std::string_view document,
                                 const storage::SourceIdentity& source) {
  if (!storage::valid(source) || document.size() != 32 || !catalogRow(key, scratch_) || path.size() > 1024 ||
      path.size() <= managedRoot_.size() || path.substr(0, managedRoot_.size()) != managedRoot_ ||
      path[managedRoot_.size()] != '/')
    return false;
  bool edition = false;
  for (unsigned i = 0; i < scratch_.fileCount; ++i)
    if (document == scratch_.files[i].digest.data()) edition = true;
  if (!edition || !copyRegistry(scratch_.alias.data())) return false;
  std::string bytes = "KCP1";
  bytes.reserve(100 + path.size());
  bytes.append(reinterpret_cast<const char*>(source.book.bytes.data()), 16);
  bytes.append(reinterpret_cast<const char*>(source.edition.bytes.data()), 16);
  bytes.append(reinterpret_cast<const char*>(source.revision.bytes.data()), 32);
  bytes.append(document);
  bytes.append(path);
  uint64_t id = 0;
  storage::JournalEntry entry;
  for (;;) {
    auto found = copies_.next("reader-sync-v1", owner(), id, id);
    if (found == storage::JournalResult::NotFound) break;
    if (found != storage::JournalResult::Ok ||
        copies_.read(id, entry, copyScratch_.data(), copyScratch_.size()) != storage::JournalResult::Ok)
      return false;
    if (entry.document == scratch_.alias.data() && entry.payload == bytes)
      return storage::FilePublish::syncParent(copyPaths_[0].data());
  }
  entry = {};
  entry.adapter = "reader-sync-v1";
  entry.owner = owner();
  entry.document = scratch_.alias.data();
  entry.payload = bytes;
  return copies_.enqueue(entry, id) == storage::JournalResult::Ok;
}
std::string ReaderLibrary::localPath(BookKey key, storage::SourceIdentity* source, std::string* document) const {
  if (!known(key) || !catalog_->read(key, scratch_)) return {};
  auto alias = scratch_.alias;
  if (!copyRegistry(alias.data())) return {};
  std::string result;
  uint64_t id = 0;
  storage::JournalEntry entry;
  for (;;) {
    auto found = copies_.next("reader-sync-v1", owner(), id, id);
    if (found == storage::JournalResult::NotFound) break;
    if (found != storage::JournalResult::Ok ||
        copies_.read(id, entry, copyScratch_.data(), copyScratch_.size()) != storage::JournalResult::Ok)
      return {};
    if (entry.document != alias.data() || entry.payload.size() < 101 || entry.payload.substr(0, 4) != "KCP1") continue;
    result = entry.payload.substr(100);
    if (source) {
      memcpy(source->book.bytes.data(), entry.payload.data() + 4, 16);
      memcpy(source->edition.bytes.data(), entry.payload.data() + 20, 16);
      memcpy(source->revision.bytes.data(), entry.payload.data() + 36, 32);
    }
    if (document) *document = entry.payload.substr(68, 32);
  }
  if (result.empty() || result.size() <= managedRoot_.size() || result.substr(0, managedRoot_.size()) != managedRoot_)
    return {};
  HalStorage books;
  if (!books.mount(managedRoot_.c_str())) return {};
  auto file = books.open(result.substr(managedRoot_.size()).c_str(), O_RDONLY);
  bool exists = file && !file.isDirectory();
  if (file && !file.close()) exists = false;
  return exists ? result : std::string{};
}
bool ReaderLibrary::localBook(std::string_view path, std::string_view document, BookKey& key) {
  if (!catalogReady()) return false;
  for (uint32_t i = 0; i < catalog_->index().count(); ++i) {
    key = {catalog_->index().provenance(), i};
    if (!catalog_->read(key, scratch_) || !copyRegistry(scratch_.alias.data())) return false;
    uint64_t cursor = 0;
    storage::JournalEntry entry;
    for (;;) {
      auto found = copies_.next("reader-sync-v1", owner(), cursor, cursor);
      if (found == storage::JournalResult::NotFound) break;
      if (found != storage::JournalResult::Ok ||
          copies_.read(cursor, entry, copyScratch_.data(), copyScratch_.size()) != storage::JournalResult::Ok)
        return false;
      if (entry.document != scratch_.alias.data() || entry.payload.size() < 101 || entry.payload.substr(0, 4) != "KCP1")
        continue;
      if (entry.payload.substr(100) == path && (document.empty() || entry.payload.substr(68, 32) == document)) {
        HalStorage books;
        if (!books.mount(managedRoot_.c_str()) || path.size() <= managedRoot_.size() ||
            path.substr(0, managedRoot_.size()) != managedRoot_)
          return false;
        auto file = books.open(std::string(path.substr(managedRoot_.size())).c_str(), O_RDONLY);
        bool ready = file && !file.isDirectory();
        if (file && !file.close()) ready = false;
        return ready;
      }
    }
  }
  return false;
}
std::string ReaderLibrary::encodeKey(BookKey key) {
  char out[64];
  snprintf(out, sizeof(out), "%08x.%016llx.%08x", key.provenance.generation,
           static_cast<unsigned long long>(key.provenance.owner), key.ordinal);
  return out;
}
bool ReaderLibrary::resolveKey(std::string_view input, BookKey& key) const {
  if (!catalogReady() || input.size() != 34 || input[8] != '.' || input[25] != '.') return false;
  key.provenance = catalog_->index().provenance();
  uint32_t generation = 0, ordinal = 0;
  uint64_t owner = 0;
  auto parse = [](std::string_view s, auto& v) {
    auto r = std::from_chars(s.data(), s.data() + s.size(), v, 16);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size();
  };
  if (!parse(input.substr(0, 8), generation) || !parse(input.substr(9, 16), owner) ||
      !parse(input.substr(26, 8), ordinal))
    return false;
  key.ordinal = ordinal;
  return generation == key.provenance.generation && owner == key.provenance.owner && known(key);
}
std::string ReaderLibrary::downloadPath() const {
  return state_.load() == DownloadState::Complete
             ? managedRoot_ + "/" + (destination_.empty() ? "book-" + std::to_string(job_) + ".epub" : destination_)
             : std::string{};
}
bool ReaderLibrary::destination(std::string_view path) {
  if (busy() || path.size() <= managedRoot_.size() + 1 || path.substr(0, managedRoot_.size()) != managedRoot_ ||
      path[managedRoot_.size()] != '/')
    return false;
  auto leaf = path.substr(managedRoot_.size() + 1);
  if (leaf.size() > 128 || leaf.find_first_of("/\\") != leaf.npos || leaf == "." || leaf == "..") return false;
  destination_ = leaf;
  return true;
}
bool ReaderLibrary::resumeTransfer(uint64_t id) {
  if (id != job_ || busy() || recoveredError_ != DownloadError::None) return false;
  if (state_.load() == DownloadState::Complete) return true;
  resumedId_ = id;
  bool accepted = download(transferBook_, transferChoice_) == CommandStatus::Accepted;
  resumedId_ = 0;
  return accepted;
}
CommandStatus ReaderLibrary::showBookDetails(BookKey key) {
  if (!known(key)) return CommandStatus::Unavailable;
  if (!catalogRow(key, scratch_)) return CommandStatus::Unavailable;
  const auto& row = scratch_;
  detail_ = {};
  if (!catalog_->index().summary(key, detail_.book)) return CommandStatus::Unavailable;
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
  if (!catalog_->read(key, scratch_)) return;
  const auto& row = scratch_;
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
  if (!known(key) || busy() || !catalog_->read(key, transferRow_) || choice >= transferRow_.fileCount)
    return CommandStatus::Unavailable;
  if (!joinWorker()) return CommandStatus::Unavailable;
  cancel_ = false;
  received_ = 0;
  state_ = DownloadState::Transferring;
  if (resumedId_) {
    job_ = resumedId_;
  } else if (!entropy(reinterpret_cast<uint8_t*>(&job_), sizeof(job_), nullptr) || !job_) {
    state_ = DownloadState::Failed;
    return CommandStatus::Unavailable;
  }
  recoveredError_ = DownloadError::None;
  userCanceled_ = false;
  transferBook_ = key;
  transferChoice_ = choice;
  if (destination_.empty()) destination_ = "book-" + std::to_string(job_) + ".epub";
  if (!transferRecord_) {
    storage::JournalEntry selection;
    selection.adapter = "reader-transfer-v1";
    selection.owner = owner_.data();
    selection.document = "selected";
    selection.payload = "KDL1";
    if (transferJournal_.enqueue(selection, transferRecord_) != storage::JournalResult::Ok) {
      state_ = DownloadState::Failed;
      return CommandStatus::Unavailable;
    }
  }
  if (!persistTransfer()) {
    state_ = DownloadState::Failed;
    LOG_ERR("LIBRARY", "Transfer selection not durably saved");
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
  const auto leaf =
      library.destination_.empty() ? "book-" + std::to_string(library.job_) + ".epub" : library.destination_;
  bool ok = library.adapter_.transfer(library.transferRow_, library.transferChoice_, library.downloads_, leaf,
                                      library.received_);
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
  out.error = recoveredError_ != DownloadError::None ? recoveredError_
              : out.state == DownloadState::Failed   ? DownloadError::Connection
                                                     : DownloadError::None;
  const auto& file = transferRow_.files[transferChoice_];
  out.total = file.bytes;
  out.totalKnown = file.sizeKnown;
  if (recoveredError_ == DownloadError::None && out.state != persistedState_ && !persistTransfer()) {
    out.state = DownloadState::Linking;
    out.error = DownloadError::StorageFailure;
  }
  return out;
}
CommandStatus ReaderLibrary::cancelDownload(uint64_t id) {
  if (id != job_ || !busy()) return CommandStatus::Unavailable;
  userCanceled_ = true;
  cancel_ = true;
  if (!persistTransfer()) {
    LOG_ERR("LIBRARY", "Cancel intent not durably saved");
    return CommandStatus::Unavailable;
  }
  return CommandStatus::Accepted;
}
}  // namespace booksync::posix
