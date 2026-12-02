// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveBookStatus.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "BookAuthority.h"
#include "LifecycleFinish.h"
#include "MatchBindings.h"
#include "NativeStateStore.h"
#include "SyncScopes.h"
#include "activities/reader/BookReadingStats.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/system/NetworkPhase.h"
#include "sync/BookSyncFile.h"
namespace booksync::server {
namespace {
constexpr size_t ProofBytes = 128, PositionHeader = 192;
uint64_t get(const char* p, unsigned n = 8) {
  uint64_t value = 0;
  for (unsigned i = 0; i < n; ++i) value |= uint64_t(uint8_t(p[i])) << (8 * i);
  return value;
}
void put(char* p, uint64_t value, unsigned n = 8) {
  for (unsigned i = 0; i < n; ++i) p[i] = char(value >> (8 * i));
}
bool number(std::string_view value, uint64_t& out) {
  out = 0;
  if (value.empty() || value.size() > 19) return false;
  for (char c : value) {
    if (c < '0' || c > '9' || out > (uint64_t(INT64_MAX) - uint64_t(c - '0')) / 10) return false;
    out = out * 10 + c - '0';
  }
  return out != 0;
}
void hex(const storage::Revision& digest, char* out) {
  constexpr char digits[] = "0123456789abcdef";
  for (unsigned i = 0; i < 32; ++i) {
    out[2 * i] = digits[digest.bytes[i] >> 4];
    out[2 * i + 1] = digits[digest.bytes[i] & 15];
  }
  out[64] = 0;
}
struct Proof {
  uint64_t book = 0, file = 0, nativeToken = 0;
  storage::SourceIdentity source{};
  std::array<char, 33> hash{};
  bool local = false, position = false, completed = false;
};
constexpr size_t PositionReceiptBytes = 4 + ProofBytes + 42;
std::string_view statusReceipt(std::string_view bytes) {
  if (bytes.substr(0, 4) == "BFH1") {
    std::string_view inner;
    uint64_t id;
    storage::LifecyclePhase phase;
    if (!LifecycleFinish::decode(bytes, inner, id, phase)) return {};
    return inner;
  }
  return bytes;
}
std::string_view binding(std::string_view bytes) {
  bytes = statusReceipt(bytes);
  if (bytes.substr(0, 4) == "BSFD")
    return bytes.size() == PositionReceiptBytes ? bytes.substr(4, ProofBytes) : std::string_view{};
  return bytes;
}
bool decode(std::string_view bytes, Proof& out) {
  bytes = binding(bytes);
  if (bytes.size() != ProofBytes || bytes.substr(0, 4) != "BSBF" || bytes[4] != 1 || uint8_t(bytes[5]) > 3 ||
      uint8_t(bytes[6]) > 1 || bytes[7])
    return false;
  out = {};
  out.local = bytes[5] & 1;
  out.position = bytes[5] & 2;
  out.completed = bytes[6];
  out.book = get(bytes.data() + 8);
  out.file = get(bytes.data() + 16);
  out.nativeToken = get(bytes.data() + 88);
  std::memcpy(out.source.book.bytes.data(), bytes.data() + 24, 16);
  std::memcpy(out.source.edition.bytes.data(), bytes.data() + 40, 16);
  std::memcpy(out.source.revision.bytes.data(), bytes.data() + 56, 32);
  std::memcpy(out.hash.data(), bytes.data() + 96, 32);
  if (!out.book || out.book > INT64_MAX || out.source.book == storage::BookId{} || (out.position && !out.local))
    return false;
  return out.local ? storage::valid(out.source) && out.file : !out.file && !out.nativeToken && !out.position;
}
void encode(const Proof& value, BookStatusPlan& plan) {
  plan.proof.fill(0);
  auto* out = plan.proof.data();
  std::memcpy(out, "BSBF", 4);
  out[4] = 1;
  out[5] = value.local | value.position << 1;
  out[6] = value.completed;
  put(out + 8, value.book);
  put(out + 16, value.file);
  put(out + 88, value.nativeToken);
  std::memcpy(out + 24, value.source.book.bytes.data(), 16);
  std::memcpy(out + 40, value.source.edition.bytes.data(), 16);
  std::memcpy(out + 56, value.source.revision.bytes.data(), 32);
  std::memcpy(out + 96, value.hash.data(), 32);
  plan.proofBytes = ProofBytes;
}
bool statusFileAdmitted(void*) { return !networkAdmission().busy() || networkAdmission().permitted(); }
bool closed(void*, const char* path) { return bookFileClosed(path); }
struct Workspace {
  storage::ScopeView scope;
  NativeStateDocument stateDocument{};
  std::array<char, 85> receipt{};
  CatalogRow row{};
  storage::IndexRecord local{};
  DownloadSpec retained{};
  MatchBindings bindings;
  BookAuthority authority;
  std::array<char, 6000> scratch{};
  std::array<std::array<char, 192>, 3> paths{};
  std::array<char, 65> key{};
  explicit Workspace(storage::ScopeView scope) : scope(scope), bindings(scope, statusFileAdmitted, nullptr, closed) {}
  bool locate(Proof& proof) {
    std::snprintf(row.alias.data(), row.alias.size(), "%llu", static_cast<unsigned long long>(proof.book));
    uint64_t file = 0;
    return bindings.bind(row, local, scratch.data(), scratch.size(), &file) && file == proof.file &&
           local.source == proof.source && local.path[0] && bookFileClosed(local.path.data());
  }
  bool statePaths(const Proof& proof, const char* prefix) {
    storage::Revision digest;
    if (!storage::SourceFile::lookupDigest({scope.server,
                                            scope.account,
                                            {reinterpret_cast<const char*>(proof.source.book.bytes.data()), 16},
                                            {reinterpret_cast<const char*>(proof.source.edition.bytes.data()), 16},
                                            {reinterpret_cast<const char*>(proof.source.revision.bytes.data()), 32}},
                                           digest))
      return false;
    hex(digest, key.data());
    std::snprintf(paths[0].data(), paths[0].size(), "/.booksync/%s-%s.%s", prefix, key.data(),
                  std::strcmp(prefix, "status-native") == 0 ? "journal" : "state");
    for (unsigned i = 1; i < 3; ++i)
      std::snprintf(paths[i].data(), paths[i].size(), "%s%s", paths[0].data(), i == 1 ? ".tmp" : ".bak");
    return true;
  }
};
static_assert(sizeof(Workspace) <= 24 * 1024);
bool rawPosition(const std::string& cache, std::array<uint8_t, 40>& raw, uint8_t& a, uint8_t& b,
                 progress_record::Fields* fields = nullptr) {
  raw.fill(0);
  a = b = 0;
  for (unsigned i = 0; i < 2; ++i) {
    const auto path = cache + "/progress.bin" + (i ? ".bak" : "");
    auto file = Storage.open(path.c_str(), O_RDONLY);
    uint8_t length = 0;
    if (file) {
      const auto size = file.fileSize();
      if (size > 20 || file.read(raw.data() + 20 * i, size) != int(size)) {
        file.close();
        return false;
      }
      length = size;
      if (!file.close()) return false;
    }
    (i ? b : a) = length;
  }
  const auto first = progress_record::decode(raw.data(), a), second = progress_record::decode(raw.data() + 20, b);
  const auto selected = progress_record::newest(first, second);
  if ((a || b) && selected == progress_record::NONE) return false;
  if (fields && selected != progress_record::NONE)
    *fields = selected == progress_record::PRIMARY ? first.fields : second.fields;
  return true;
}
ReadingStatus reading(CatalogReading value) {
  switch (value) {
    case CatalogReading::Unstarted:
      return ReadingStatus::Unread;
    case CatalogReading::InProgress:
      return ReadingStatus::Reading;
    case CatalogReading::Finished:
      return ReadingStatus::Finished;
    case CatalogReading::WantToRead:
      return ReadingStatus::WantToRead;
    case CatalogReading::Rereading:
      return ReadingStatus::Rereading;
    case CatalogReading::OnHold:
      return ReadingStatus::OnHold;
    case CatalogReading::Abandoned:
      return ReadingStatus::Abandoned;
    default:
      return ReadingStatus::Unknown;
  }
}
class Source final : public BookStatusSource {
  LiveAdapter& adapter_;
  BookPositionMapper mapper_;
  bool currentPosition(storage::ScopeView, const storage::JournalEntry&);
  bool native(storage::ScopeView, const storage::JournalEntry*, std::string_view proof, ReadingStatus, uint64_t, bool,
              bool = false);

 public:
  Source(LiveAdapter& adapter, BookPositionMapper mapper) : adapter_(adapter), mapper_(mapper) {}
  bool supports(ReadingStatus status) const override {
    return status != ReadingStatus::Unknown && status != ReadingStatus::Rereading &&
           status <= ReadingStatus::WantToRead;
  }
  bool prepare(storage::ScopeView, const CatalogRow&, BookStatusPlan&) override;
  bool apply(const BookStatusPlan&, ReadingStatus, uint64_t) override;
  bool acceptsUndo(const BookStatusPlan& plan, const storage::JournalEntry& entry) override {
    return currentPosition(plan.scope, entry) &&
           native(plan.scope, &entry, {plan.proof.data(), plan.proofBytes}, ReadingStatus::Unknown, entry.id, false);
  }
  bool readingStatusView(storage::ScopeView, const CatalogRow&, ReadingStatus&) override;
  bool admits(storage::ScopeView, const storage::JournalEntry&) override;
  bool applyFinish(storage::ScopeView, const storage::JournalEntry&, const FinishIntent&) override;
  bool position(storage::ScopeView, const storage::JournalEntry&, BookStatusPosition&) override;
  bool positionDelivered(storage::ScopeView, const storage::JournalEntry&) override;
};
bool Source::prepare(storage::ScopeView scope, const CatalogRow& row, BookStatusPlan& plan) {
  plan = {};
  plan.scope = scope;
  plan.before.status = reading(row.reading);
  if (plan.before.status == ReadingStatus::Unknown || !adapter_.localQueue(scope, plan.paths)) return false;
  Proof proof;
  if (!number(row.alias.data(), proof.book)) return false;
  std::snprintf(plan.document.data(), plan.document.size(), "%s", row.alias.data());
  // One cold reused catalog/receipt frame; native parser buffers and native-state
  // codec buffers have disjoint lifetimes rather than accumulating on the stack.
  auto work = makeUniqueNoThrow<Workspace>(scope);
  if (!work) {
    LOG_ERR("BSF", "Status resolution workspace unavailable");
    return false;
  }
  if (!work->bindings.bind(row, work->local, work->scratch.data(), work->scratch.size(), &proof.file)) return false;
  if (storage::valid(work->local.source)) {
    if (!bookFileClosed(work->local.path.data())) return false;
    proof.local = true;
    proof.source = work->local.source;
    if (!work->authority.retain(scope, row.alias.data(), proof.source.book, work->scratch.data(), work->scratch.size()))
      return false;
    char file[24];
    std::snprintf(file, sizeof(file), "%llu", static_cast<unsigned long long>(proof.file));
    if (work->bindings.retainedCopyClaim(row, file, work->retained, work->scratch.data(), work->scratch.size()) !=
        storage::MatchStatus::Unique)
      return false;
    std::memcpy(proof.hash.data(), work->retained.proof.data(), 32);
    const std::string path(work->local.path.data());
    const auto cache = BookSyncFile::cachePathFor(path);
    if (cache.empty() || !BookReadingStats::completionToken(cache, proof.nativeToken)) return false;
    auto stats = makeUniqueNoThrow<BookReadingStats>(BookReadingStats::load(cache));
    if (!stats) {
      LOG_ERR("BSF", "Status native snapshot unavailable");
      return false;
    }
    proof.completed = stats->isCompleted;
    stats.reset();
    std::array<uint8_t, 40> raw{};
    uint8_t a = 0, b = 0;
    progress_record::Fields fields;
    if (!rawPosition(cache, raw, a, b, &fields)) return false;
    if (a || b) {
      const auto at = bookObservationTime();
      if (!at || !fields.hasVisibleTextOffset || !work->statePaths(proof, "status-map")) return false;
      const std::string privateCache = "/.booksync/status-map-" + std::string(work->key.data());
      double fraction = 0;
      auto* out = plan.position.data();
      if (!mapper_ || !mapper_(path, privateCache, fields, out + PositionHeader, 1024, fraction)) return false;
      proof.position = true;
      encode(proof, plan);
      std::memcpy(out, "BSFP", 4);
      std::memcpy(out + 4, plan.proof.data(), ProofBytes);
      put(out + 132, at);
      uint64_t bits;
      std::memcpy(&bits, &fraction, 8);
      put(out + 140, bits);
      const auto length = std::strlen(out + PositionHeader);
      put(out + 148, length, 2);
      out[150] = a;
      out[151] = b;
      std::memcpy(out + 152, raw.data(), raw.size());
      plan.positionBytes = PositionHeader + length;
    }
  } else {
    proof.file = 0;
    if (!work->authority.resolve(scope, row.alias.data(), proof.source.book, work->scratch.data(),
                                 work->scratch.size()))
      return false;
  }
  encode(proof, plan);
  return true;
}
bool Source::readingStatusView(storage::ScopeView scope, const CatalogRow& row, ReadingStatus& status) {
  struct View {
    std::array<std::array<char, 192>, 3> paths{};
    std::array<char, 6000> scratch{};
  };
  auto work = makeUniqueNoThrow<View>();
  if (!work) {
    LOG_ERR("BSF", "Saved status workspace unavailable");
    return false;
  }
  if (!adapter_.localQueue(scope, work->paths)) return false;
  storage::LifecycleJournal journal({work->paths[0].data(), work->paths[1].data(), work->paths[2].data()});
  if (journal.recover() != storage::JournalResult::Ok) return false;
  uint64_t cursor = 0;
  bool found = false;
  storage::JournalResult step;
  while ((step = journal.next(scope.server, scope.account, cursor, cursor)) == storage::JournalResult::Ok) {
    storage::JournalEntry entry;
    FinishIntent intent;
    if (journal.read(cursor, entry, work->scratch.data(), work->scratch.size()) != storage::JournalResult::Ok)
      return false;
    if (entry.document == row.alias.data() && Finish::decode(entry.payload, intent)) {
      status = entry.checkpoint == "BSFC1" ? intent.before.status : intent.desired.status;
      found = true;
    }
  }
  return step == storage::JournalResult::NotFound && found;
}
bool Source::native(storage::ScopeView scope, const storage::JournalEntry* entry, std::string_view bytes,
                    ReadingStatus desired, uint64_t id, bool write, bool confirmed) {
  const auto failure = [](const char* stage) {
    LOG_ERR("BSF", "Native status %s unavailable", stage);
    return false;
  };
  Proof proof;
  if (!decode(bytes, proof)) return failure("binding");
  uint64_t document = 0;
  if (entry && (!number(entry->document, document) || document != proof.book)) return failure("document");
  if (!proof.local) return true;
  auto work = makeUniqueNoThrow<Workspace>(scope);
  if (!work) {
    LOG_ERR("BSF", "Status apply workspace unavailable");
    return false;
  }
  if (!work->locate(proof)) return failure("closed source");
  const std::string path(work->local.path.data());
  const auto cache = BookSyncFile::cachePathFor(path);
  const auto receipt = entry ? statusReceipt(entry->checkpoint) : std::string_view{};
  if (proof.position && receipt.substr(0, 4) == "BSFD") {
    std::array<uint8_t, 40> raw{};
    uint8_t a = 0, b = 0;
    if (receipt.size() != PositionReceiptBytes || !rawPosition(cache, raw, a, b) || a != uint8_t(receipt[172]) ||
        b != uint8_t(receipt[173]) || std::memcmp(raw.data(), receipt.data() + 132, 40))
      return failure("newer native position");
  }
  uint64_t nativeToken = 0;
  if (cache.empty() || !BookReadingStats::completionToken(cache, nativeToken) ||
      !work->statePaths(proof, "status-native"))
    return failure("native version");
  storage::LifecycleJournal receipts({work->paths[0].data(), work->paths[1].data(), work->paths[2].data()},
                                     {256 * 1024, 64});
  if (receipts.recover() != storage::JournalResult::Ok) return failure("receipt journal");
  uint64_t cursor = 0, lastEvent = 0, lastToken = 0;
  bool lastCompleted = false;
  unsigned count = 0;
  storage::JournalResult step;
  while ((step = receipts.next(scope.server, scope.account, cursor, cursor)) == storage::JournalResult::Ok) {
    storage::JournalEntry receipt;
    if (receipts.read(cursor, receipt, work->scratch.data(), work->scratch.size()) != storage::JournalResult::Ok ||
        receipt.document != "native-status" || receipt.payload.size() != work->receipt.size() ||
        receipt.payload.substr(0, 4) != "BSNA" || receipt.acknowledged != storage::LifecycleJournal::AllPhases ||
        receipt.attempting || uint8_t(receipt.payload[84]) > 1)
      return false;
    storage::SourceIdentity source;
    std::memcpy(source.book.bytes.data(), receipt.payload.data() + 4, 16);
    std::memcpy(source.edition.bytes.data(), receipt.payload.data() + 20, 16);
    std::memcpy(source.revision.bytes.data(), receipt.payload.data() + 36, 32);
    if (source != proof.source) return false;
    lastEvent = get(receipt.payload.data() + 68);
    lastToken = get(receipt.payload.data() + 76);
    lastCompleted = receipt.payload[84];
    ++count;
  }
  if (step != storage::JournalResult::NotFound || count != receipts.pending()) return false;
  FinishIntent intent;
  if (entry && !Finish::decode(entry->payload, intent)) return false;
  bool ownEvent = lastEvent == id && lastToken == nativeToken;
  if (!ownEvent && entry && lastEvent > id && lastToken == nativeToken &&
      (!write || desired == intent.desired.status)) {
    // A held newer choice can be canceled back to this earlier pending one.
    // Prove that exact restoration from F20, never just equal native flags.
    if (!adapter_.localQueue(scope, work->paths)) return failure("restored choice scope");
    storage::LifecycleJournal choices({work->paths[0].data(), work->paths[1].data(), work->paths[2].data()});
    storage::JournalEntry canceled;
    FinishIntent restored;
    ownEvent =
        choices.recover() == storage::JournalResult::Ok &&
        choices.read(lastEvent, canceled, work->scratch.data(), work->scratch.size()) == storage::JournalResult::Ok &&
        canceled.adapter == scope.server && canceled.owner == scope.account && canceled.document == entry->document &&
        canceled.checkpoint == "BSFC1" && !canceled.attempting && Finish::decode(canceled.payload, restored) &&
        restored.before.status == intent.desired.status &&
        lastCompleted == (intent.desired.status == ReadingStatus::Finished);
    if (!work->statePaths(proof, "status-native")) return failure("restored choice receipt");
  }
  if (!write) return ownEvent;
  const bool completed = desired == ReadingStatus::Finished;
  const bool own = ownEvent && lastCompleted == completed;
  if (!own && lastEvent > id) return failure("superseded local choice");
  const uint64_t original = intent.undoOf ? intent.undoOf : id;
  const bool undo = entry && (intent.undoOf || entry->checkpoint == "BSFC1");
  const bool priorOwn = lastEvent == original && lastToken == nativeToken;
  if (!own && !(undo ? priorOwn : nativeToken == proof.nativeToken)) return failure("stale native choice");
  if (!own) {
    auto stats = makeUniqueNoThrow<BookReadingStats>(BookReadingStats::load(cache));
    if (!stats) {
      LOG_ERR("BSF", "Status native writer unavailable");
      return false;
    }
    if (stats->isCompleted != completed) {
      if (!Storage.ensureDirectoryExists(cache.c_str()) || !stats->saveCompletion(cache, completed))
        return failure("native stats write");
      BookSyncFile::onFinishedChanged(path, completed);
    }
    if (!BookReadingStats::completionToken(cache, nativeToken)) return failure("saved native version");
    auto* payload = work->receipt.data();
    std::memcpy(payload, "BSNA", 4);
    std::memcpy(payload + 4, proof.source.book.bytes.data(), 16);
    std::memcpy(payload + 20, proof.source.edition.bytes.data(), 16);
    std::memcpy(payload + 36, proof.source.revision.bytes.data(), 32);
    put(payload + 68, id);
    put(payload + 76, nativeToken);
    payload[84] = completed;
    uint64_t receipt = 0;
    if (receipts.enqueue({0,
                          scope.server,
                          scope.account,
                          "native-status",
                          {payload, work->receipt.size()},
                          {},
                          storage::LifecycleJournal::AllPhases},
                         receipt) != storage::JournalResult::Ok)
      return false;
    // The latest durable receipt supersedes older native versions. Publish it
    // before reclaiming predecessors so interrupted cleanup retains authority.
    uint64_t older = 0;
    while (receipts.next(scope.server, scope.account, older, older) == storage::JournalResult::Ok) {
      if (older != receipt && receipts.finish(older) != storage::JournalResult::Ok) return false;
    }
  }
  // Fence ordinary F18d exchange while this explicit F20 choice is pending.
  // Confirmation releases that fence without replaying a synthetic native
  // status through the independent background state protocol.
  if (!work->statePaths(proof, "native")) return false;
  auto scratch = makeUniqueNoThrow<char[]>(NativeStateStore::MaxBytes);
  if (!scratch) {
    LOG_ERR("BSF", "Native status fence codec unavailable");
    return false;
  }
  NativeStateStore state({work->paths[0].data(), work->paths[1].data(), work->paths[2].data()}, scratch.get(),
                         NativeStateStore::MaxBytes);
  auto& publication = work->stateDocument;
  const auto restored = state.load(scope, proof.source, publication);
  if (restored != NativeStateLoad::Ready && restored != NativeStateLoad::Missing) return false;
  if (restored == NativeStateLoad::Missing) {
    publication = {};
    publication.scope = scope;
    publication.source = proof.source;
  }
  if (!own) {
    if (publication.token == UINT64_MAX) return false;
    ++publication.token;
  }
  publication.manualStatusPending = !confirmed;
  publication.local.statusKnown = false;
  publication.local.status = {};
  return state.save(publication);
}
bool Source::apply(const BookStatusPlan& plan, ReadingStatus status, uint64_t id) {
  storage::LifecycleJournal journal(plan.journalPaths());
  if (journal.recover() != storage::JournalResult::Ok) return false;
  auto bytes = makeUniqueNoThrow<char[]>(6000);
  if (!bytes) {
    LOG_ERR("BSF", "Status apply event workspace unavailable");
    return false;
  }
  if (plan.positionBytes) {
    const storage::JournalEntry captured{0,
                                         plan.scope.server,
                                         plan.scope.account,
                                         plan.document.data(),
                                         {plan.position.data(), plan.positionBytes},
                                         {plan.proof.data(), plan.proofBytes}};
    BookStatusPosition current;
    if (!position(plan.scope, captured, current)) return false;
  }
  storage::JournalEntry entry;
  return journal.read(id, entry, bytes.get(), 6000) == storage::JournalResult::Ok &&
         native(plan.scope, &entry, {plan.proof.data(), plan.proofBytes}, status, id, true,
                entry.checkpoint == "BSFC1");
}
bool Source::currentPosition(storage::ScopeView scope, const storage::JournalEntry& entry) {
  FinishIntent intent;
  if (!Finish::decode(entry.payload, intent)) return false;
  if (intent.bookOnly) return true;
  const auto receipt = statusReceipt(entry.checkpoint);
  if (receipt.substr(0, 4) == "BSFD") return receipt.size() == PositionReceiptBytes;
  struct PendingPosition {
    std::array<std::array<char, 192>, 3> paths{};
    std::array<char, 6000> scratch{};
  };
  auto pending = makeUniqueNoThrow<PendingPosition>();
  if (!pending) {
    LOG_ERR("BSF", "Status position recovery workspace unavailable");
    return false;
  }
  if (!adapter_.localQueue(scope, pending->paths)) return false;
  storage::LifecycleJournal journal({pending->paths[0].data(), pending->paths[1].data(), pending->paths[2].data()});
  storage::JournalEntry captured;
  BookStatusPosition current;
  return journal.recover() == storage::JournalResult::Ok &&
         journal.read(intent.position, captured, pending->scratch.data(), pending->scratch.size()) ==
             storage::JournalResult::Ok &&
         position(scope, captured, current);
}
bool Source::admits(storage::ScopeView scope, const storage::JournalEntry& entry) {
  if (entry.adapter != scope.server || entry.owner != scope.account) return false;
  if (native(scope, &entry, entry.checkpoint, ReadingStatus::Unknown, entry.id, false)) return true;
  FinishIntent intent;
  if (!Finish::decode(entry.payload, intent) || Finish::settled(entry) || !currentPosition(scope, entry)) return false;
  return native(scope, &entry, entry.checkpoint, intent.desired.status, entry.id, true) &&
         native(scope, &entry, entry.checkpoint, ReadingStatus::Unknown, entry.id, false);
}
bool Source::applyFinish(storage::ScopeView scope, const storage::JournalEntry& entry, const FinishIntent& intent) {
  return admits(scope, entry) && native(scope, &entry, entry.checkpoint, intent.desired.status, entry.id, true, true);
}
bool Source::position(storage::ScopeView scope, const storage::JournalEntry& entry, BookStatusPosition& output) {
  if (entry.adapter != scope.server || entry.owner != scope.account || !isBookPosition(entry.payload) ||
      entry.payload.size() < PositionHeader)
    return false;
  Proof proof;
  const auto bytes = entry.payload;
  if (!decode(bytes.substr(4, ProofBytes), proof) || !proof.position ||
      binding(entry.checkpoint) != bytes.substr(4, ProofBytes) ||
      get(bytes.data() + 148, 2) != bytes.size() - PositionHeader || uint8_t(bytes[150]) > 20 ||
      uint8_t(bytes[151]) > 20)
    return false;
  auto work = makeUniqueNoThrow<Workspace>(scope);
  if (!work) {
    LOG_ERR("BSF", "Status position validation unavailable");
    return false;
  }
  if (!work->locate(proof)) return false;
  std::array<uint8_t, 40> raw{};
  uint8_t a = 0, b = 0;
  if (!rawPosition(BookSyncFile::cachePathFor(work->local.path.data()), raw, a, b) || a != uint8_t(bytes[150]) ||
      b != uint8_t(bytes[151]) || std::memcmp(raw.data(), bytes.data() + 152, raw.size()))
    return false;
  uint64_t bits = get(bytes.data() + 140);
  double fraction;
  std::memcpy(&fraction, &bits, 8);
  output = {bytes.substr(PositionHeader), fraction, get(bytes.data() + 132)};
  return output.at && fraction >= 0 && fraction <= 1 && !output.locator.empty() &&
         output.locator.find('\0') == output.locator.npos;
}
bool Source::positionDelivered(storage::ScopeView scope, const storage::JournalEntry& entry) {
  BookStatusPosition position;
  return entry.acknowledged == storage::LifecycleJournal::AllPhases && !entry.attempting &&
         entry.checkpoint.substr(0, 4) == "BSFD" && this->position(scope, entry, position);
}
}  // namespace
std::unique_ptr<BookStatusSource> liveBookStatus(LiveAdapter& adapter, BookPositionMapper mapper) {
  return makeUniqueNoThrow<Source>(adapter, mapper);
}
bool LiveAdapter::localQueue(storage::ScopeView expected, std::array<std::array<char, 192>, 3>& out) const {
  struct Frame {
    storage::Revision lookup;
    SyncScope scope;
    std::array<std::array<char, 192>, 3> paths{};
    std::array<char, 65> key{};
  };
  auto work = makeUniqueNoThrow<Frame>();
  if (!work) {
    LOG_ERR("BSF", "Local status scope workspace unavailable");
    return false;
  }
  for (const auto& login : logins_) {
    if (!login || login->kind != LoginKind::Sync) continue;
    if (!storage::SourceFile::lookupDigest({"BookSync sync connector v1", login->origin.data(), login->user.data()},
                                           work->lookup))
      return false;
    hex(work->lookup, work->key.data());
    std::snprintf(work->paths[0].data(), work->paths[0].size(), "/.booksync/scope-%s.authority", work->key.data());
    for (unsigned i = 1; i < 3; ++i)
      std::snprintf(work->paths[i].data(), work->paths[i].size(), "%s%s", work->paths[0].data(),
                    i == 1 ? ".tmp" : ".bak");
    SyncScopes scopes({work->paths[0].data(), work->paths[1].data(), work->paths[2].data()});
    if (!scopes.select(work->lookup.bytes, nullptr, nullptr, work->scope) || work->scope.scopeTokens() != expected)
      continue;
    std::snprintf(out[0].data(), out[0].size(), "/.booksync/queue-%s.journal", work->key.data());
    for (unsigned i = 1; i < 3; ++i)
      std::snprintf(out[i].data(), out[i].size(), "%s%s", out[0].data(), i == 1 ? ".tmp" : ".bak");
    return true;
  }
  return false;
}
bool bookStatusIdentity(const storage::JournalEntry& entry, storage::LifecycleJournal& journal, char* scratch, size_t n,
                        storage::BookId& book) {
  Proof proof;
  if (isBookPosition(entry.payload)) {
    if (entry.payload.size() < 4 + ProofBytes || !decode(entry.payload.substr(4, ProofBytes), proof)) return false;
  } else {
    FinishIntent intent;
    if (!Finish::decode(entry.payload, intent)) return false;
    if (!entry.checkpoint.empty()) {
      if (!decode(entry.checkpoint, proof)) return false;
    } else {
      storage::JournalEntry position;
      if (!intent.position || journal.read(intent.position, position, scratch, n) != storage::JournalResult::Ok ||
          !isBookPosition(position.payload) || position.payload.size() < 4 + ProofBytes ||
          !decode(position.payload.substr(4, ProofBytes), proof))
        return false;
    }
  }
  book = proof.source.book;
  return true;
}
bool isBookPosition(std::string_view payload) { return payload.substr(0, 4) == "BSFP"; }
PhaseOutcome deliverBookPosition(const SyncWriterToken& token, const PhaseRequest& request, PhaseHttp& wire,
                                 BookStatusSource& source, storage::ScopeView scope, char* output, size_t capacity) {
  BookStatusPosition position;
  if (!request.confirmedCheckpoint || !source.position(scope, request.entry, position))
    return PhaseOutcome::Unavailable;
  if (request.phase != storage::LifecyclePhase::Progress) return PhaseOutcome::Confirmed;
  if (request.entry.checkpoint.substr(0, 4) == "BSFD") return PhaseOutcome::Confirmed;
  if (request.reconcile) return PhaseOutcome::Uncertain;
  Proof proof;
  if (!decode(request.entry.checkpoint, proof) || capacity < PositionReceiptBytes) return PhaseOutcome::Unavailable;
  const auto reply = wire.exchange(
      token, ProgressQuery{proof.hash.data(), true, position.fraction, position.locator, position.at}, false);
  if (reply.result != ProgressResult::Ok)
    return reply.result == ProgressResult::Uncertain ? PhaseOutcome::Uncertain : PhaseOutcome::Unavailable;
  std::memcpy(output, "BSFD", 4);
  std::memcpy(output + 4, binding(request.entry.checkpoint).data(), ProofBytes);
  std::memcpy(output + 132, request.entry.payload.data() + 152, 40);
  output[172] = request.entry.payload[150];
  output[173] = request.entry.payload[151];
  *request.confirmedCheckpoint = {output, PositionReceiptBytes};
  return PhaseOutcome::Checkpointed;
}
PhaseOutcome deliverBookStatus(const SyncWriterToken& token, const FinishRequest& request, PhaseHttp& wire,
                               Account& account, BookStatusSource& source, storage::ScopeView scope, char* output,
                               size_t capacity) {
  struct Native final : FinishNative {
    BookStatusSource& source;
    storage::ScopeView scope;
    Native(BookStatusSource& value, storage::ScopeView scope) : source(value), scope(scope) {}
    bool resolve(std::string_view bytes, MatchCheckpoint& out) override {
      Proof proof;
      if (!decode(bytes, proof)) return false;
      out = {};
      out.source = proof.source;
      out.bookId = proof.book;
      out.bookFileId = proof.file;
      // Views must borrow the durable checkpoint, not a temporary decode frame.
      const auto raw = binding(bytes);
      out.hash = proof.local ? raw.substr(96, 32) : std::string_view{};
      return true;
    }
    bool admits(const storage::JournalEntry& entry, const MatchCheckpoint&) override {
      return source.admits(scope, entry);
    }
    bool apply(const storage::JournalEntry& entry, const FinishIntent& intent, const MatchCheckpoint&) override {
      return source.applyFinish(scope, entry, intent);
    }
  } native(source, scope);
  LifecycleFinish handler(account, scope, native, wire, output, capacity);
  return handler.run(token, request);
}
}  // namespace booksync::server
