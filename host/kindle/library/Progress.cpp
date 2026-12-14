// SPDX-License-Identifier: GPL-3.0-or-later
#include "Progress.h"

#include <Logging.h>
#include <Memory.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wolfssl/wolfcrypt/md5.h>
#include <wolfssl/wolfcrypt/sha256.h>

#include <cmath>
#include <cstring>
namespace booksync::posix {
namespace {
wire::Id error(wire::Value& v, std::string_view text) {
  auto n = v.object();
  v.set(n, "error", v.text(text));
  return n;
}
std::string token(uint64_t n) { return std::to_string(n); }
std::string hex(const uint8_t* p, size_t n) {
  static constexpr char digits[] = "0123456789abcdef";
  std::string result;
  result.reserve(n * 2);
  for (size_t i = 0; i < n; ++i) {
    result += digits[p[i] >> 4];
    result += digits[p[i] & 15];
  }
  return result;
}
bool documentValid(std::string_view s) {
  if (s.size() != 32) return false;
  for (char c : s)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}
storage::PositionValue valueOf(const ProgressPoint& p) {
  storage::PositionValue v;
  if (!p.present) return v;
  v.present = p.present;
  v.percentagePresent = p.percentageKnown;
  v.percentage = p.percentage;
  v.at = p.at;
  v.kind = 2;
  v.version = 1;
  v.raw = p.position;
  v.label = p.label;
  v.reset = p.reset;
  v.browser = p.web;
  return v;
}
wire::Id readPoint(wire::Value& out, const storage::PositionValue& value) {
  auto n = out.object();
  if (!value.present) return n;
  if (value.percentagePresent) out.set(n, "percentage", out.number(value.percentage));
  if (!value.raw.empty()) out.set(n, "position", out.text(value.raw));
  out.set(n, "timestamp", out.number(value.at));
  out.set(n, "reset", out.boolean(value.reset));
  out.set(n, "web", out.boolean(value.browser));
  if (!value.label.empty()) out.set(n, "label", out.text(value.label));
  return n;
}

}  // namespace
Progress::Progress(ReaderLibrary& library) : library_(library) {
  snapshotBytes_.reserve(LibraryBytes);
  library_.adapter().progressPhase(phaseCall, this);
}
Progress::~Progress() {
  owner_.reset();
  library_.adapter().progressPhase(nullptr, nullptr);
}
bool Progress::recover() { return journal_.recover() == storage::JournalResult::Ok && Storage.mkdir("/.booksync"); }
void Progress::booksRoot(std::string_view root) { root_ = root; }
bool Progress::activate() {
  if (library_.owner().empty()) return false;
  if (active_ && account_ == library_.owner()) return true;
  owner_.reset();
  active_ = false;
  account_ = library_.owner();
  // Reusable host-only serial owner; scratch remains alive until owner teardown.
  owner_ = makeUniqueNoThrow<SyncOwner>(journal_, library_.adapter(), "reader-sync-v1", account_, ownerScratch_.data(),
                                        ownerScratch_.size());
  if (!owner_) {
    LOG_ERR("PROGRESS", "Owner allocation failed");
    return false;
  }
  active_ = owner_->activate() == SyncResult::Ready;
  return active_;
}
bool Progress::bind(std::string_view document, std::string_view path) {
  if (!documentValid(document) || account_ != library_.owner()) return false;
  storage::SourceIdentity wanted{};
  if (!path.empty()) {
    if (root_.empty() || path.size() <= root_.size() || path.substr(0, root_.size()) != root_ ||
        path[root_.size()] != '/')
      return false;
    // Pin and validate every component; no symlinks/special files or traversal.
    HalStorage books;
    if (!books.mount(root_.c_str())) return false;
    auto file = books.open(std::string(path.substr(root_.size())).c_str(), O_RDONLY);
    if (!file || file.isDirectory()) {
      if (file) file.close();
      return false;
    }
    wc_Sha256 hash{};
    bool ok = !wc_InitSha256(&hash);
    while (ok) {
      int n = file.read(hashScratch_.data(), hashScratch_.size());
      if (n < 0) {
        ok = false;
        break;
      }
      if (!n) break;
      ok = !wc_Sha256Update(&hash, hashScratch_.data(), n);
    }
    ok = ok && !wc_Sha256Final(&hash, wanted.revision.bytes.data());
    wc_Sha256Free(&hash);
    // KOReader's sampled native document checksum is independently checked;
    // a supplied checksum cannot bind a different book's locator to this file.
    wc_Md5 native{};
    std::array<uint8_t, 16> digest{};
    bool initialized = wc_InitMd5(&native) == 0;
    ok = ok && initialized;
    const uint64_t length = file.fileSize64();
    for (unsigned i = 0; i < 12 && ok; ++i) {
      uint64_t offset = i ? 1024ull << (2 * (i - 1)) : 0;
      if (offset >= length) break;
      size_t count = std::min<uint64_t>(1024, length - offset);
      ok = file.seek64(offset) && file.read(hashScratch_.data(), count) == int(count) &&
           !wc_Md5Update(&native, hashScratch_.data(), count);
    }
    ok = ok && !wc_Md5Final(&native, digest.data());
    if (initialized) wc_Md5Free(&native);
    ok = ok && hex(digest.data(), digest.size()) == document;
    if (!file.close()) ok = false;
    if (!ok) {
      LOG_ERR("PROGRESS", "Source revision unavailable");
      return false;
    }
  }
  // One retained registry per native document, rather than imposing the
  // lifecycle outbox's 64-entry bound on the entire library. Rebind only while
  // quiescent; recover() revalidates complete generations before every use.
  int pathBytes = snprintf(bindingPaths_[0].data(), bindingPaths_[0].size(), "/.booksync/binding-v1-%s-%.*s",
                           account_.c_str(), int(document.size()), document.data());
  if (pathBytes <= 0 || size_t(pathBytes) + 4 >= bindingPaths_[0].size()) return false;
  for (size_t i = 1; i < 3; ++i) {
    memcpy(bindingPaths_[i].data(), bindingPaths_[0].data(), pathBytes);
    memcpy(bindingPaths_[i].data() + pathBytes, i == 1 ? ".tmp" : ".bak", 5);
  }
  if (bindings_.recover() != storage::JournalResult::Ok) return false;
  uint64_t id = 0;
  storage::JournalEntry entry;
  bool found = false;
  storage::JournalResult result;
  while ((result = bindings_.next("reader-sync-v1", account_, id, id)) == storage::JournalResult::Ok) {
    if (bindings_.read(id, entry, bindingScratch_.data(), bindingScratch_.size()) != storage::JournalResult::Ok)
      return false;
    if (entry.document != document || entry.payload.size() < 68 || entry.payload.substr(0, 4) != "KSB1") continue;
    storage::SourceIdentity candidate;
    memcpy(candidate.book.bytes.data(), entry.payload.data() + 4, 16);
    memcpy(candidate.edition.bytes.data(), entry.payload.data() + 20, 16);
    memcpy(candidate.revision.bytes.data(), entry.payload.data() + 36, 32);
    auto savedPath = entry.payload.substr(68);
    if (path.empty()) {
      if (found && candidate != source_) return false;
    } else if (savedPath != path || candidate.revision != wanted.revision)
      continue;
    source_ = candidate;
    path_ = savedPath;
    found = true;
  }
  if (result != storage::JournalResult::NotFound) return false;
  if (!found) {
    if (path.empty() || !entropy(wanted.book.bytes.data(), 16, nullptr) ||
        !entropy(wanted.edition.bytes.data(), 16, nullptr))
      return false;
    std::string bytes = "KSB1";
    bytes.reserve(68 + path.size());
    bytes.append(reinterpret_cast<const char*>(wanted.book.bytes.data()), 16);
    bytes.append(reinterpret_cast<const char*>(wanted.edition.bytes.data()), 16);
    bytes.append(reinterpret_cast<const char*>(wanted.revision.bytes.data()), 32);
    bytes.append(path);
    storage::JournalEntry binding;
    binding.adapter = "reader-sync-v1";
    binding.owner = account_;
    binding.document = document;
    binding.payload = bytes;
    if (bindings_.enqueue(binding, id) != storage::JournalResult::Ok) return false;
    source_ = wanted;
    path_ = path;
  }
  document_ = document;
  return loadRecord();
}
bool Progress::loadRecord() {
  storage::ScopeView scope{"reader-sync-v1", account_};
  if (!paths_.set(scope, source_, "position")) return false;
  storage::PositionStore store(paths_.paths());
  record_ = {};
  auto result = store.load(scope, source_, record_, positionScratch_.data(), positionScratch_.size());
  if (result == storage::PositionLoad::Missing) {
    record_.scope = scope;
    record_.source = source_;
    return true;
  }
  return result == storage::PositionLoad::Ready;
}
bool Progress::pull() {
  struct Context {
    Progress* self;
    ProgressPoint point;
    bool ok = false;
  } context{this, {}, false};
  const auto work = [](const SyncWriterToken& token, void* raw) {
    auto& c = *static_cast<Context*>(raw);
    c.ok = c.self->library_.adapter().progress(token, c.self->document_, c.point, false, false) ==
           ProgressExchange::Confirmed;
    return c.ok;
  };
  if (!owner_ || !owner_->inspect(work, &context)) return false;
  storage::PositionStore store(paths_.paths());
  PositionSync sync(store, record_);
  auto value = valueOf(context.point);
  if (sync.observe({"reader-sync-v1", account_}, source_, value) != PositionResult::Saved) return false;
  if (!loadRecord()) return false;
  publishSnapshot();
  return true;
}
wire::Id Progress::point(wire::Value& out, const storage::PositionValue& value) {
  auto n = out.object();
  if (value.present) {
    if (value.percentagePresent) out.set(n, "percentage", out.number(value.percentage));
    if (!value.raw.empty()) out.set(n, "position", out.text(value.raw));
    out.set(n, "at", out.number(value.at));
    out.set(n, "reset", out.boolean(value.reset));
    out.set(n, "web", out.boolean(value.browser));
    if (!value.label.empty()) out.set(n, "label", out.text(value.label));
  }
  return n;
}
std::string Progress::viewToken() const {
  // Bind consent to both account and independently issued source, not merely
  // a counter that may repeat in another reader's retained position file.
  return account_ + "." + hex(source_.book.bytes.data(), source_.book.bytes.size()) + "." + token(record_.token);
}
wire::Id Progress::snapshot(wire::Value& out) {
  auto n = out.object();
  out.set(n, "document", out.text(document_));
  out.set(n, "owner", out.text(account_));
  out.set(n, "path", out.text(path_));
  out.set(n, "remote", point(out, record_.remote));
  out.set(n, "marker", point(out, record_.marker));
  out.set(n, "token", out.text(viewToken()));
  out.set(n, "pending", out.boolean(record_.pending));
  return n;
}
bool Progress::publishSnapshot() {
  // This derived presentation file is the native client's existing cold-read
  // seam. The scoped PositionStore remains authoritative; the client validates
  // the literal grammar and path before any worker-owned policy request.
  if (path_.empty() || !loadRecord() || !Storage.mkdir("/position")) return false;
  wc_Md5 hash{};
  std::array<uint8_t, 16> digest{};
  if (wc_InitMd5(&hash)) return false;
  bool hashed = !wc_Md5Update(&hash, reinterpret_cast<const uint8_t*>(path_.data()), path_.size()) &&
                !wc_Md5Final(&hash, digest.data());
  wc_Md5Free(&hash);
  if (!hashed) return false;
  auto leaf = hex(digest.data(), digest.size()) + ".lua", stage = leaf + ".tmp";
  snapshotValue_.clear();
  auto value = snapshot(snapshotValue_);
  if (!snapshotValue_.encode(value, snapshotBytes_, true, LibraryBytes)) return false;
  auto file = Storage.open(("/position/" + stage).c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  bool ok = file && file.write(snapshotBytes_.data(), snapshotBytes_.size()) == snapshotBytes_.size() && file.sync();
  if (file && !file.close()) ok = false;
  int root = Storage.duplicateRoot();
  int directory = root >= 0 ? openat(root, "position", O_RDONLY | O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC) : -1;
  if (root >= 0) close(root);
  struct stat st{};
  if (directory < 0) ok = false;
  if (ok && fstatat(directory, leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
    ok = S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_nlink == 1 && !(st.st_mode & 077);
  } else if (ok && errno != ENOENT)
    ok = false;
  if (ok) ok = !renameat(directory, stage.c_str(), directory, leaf.c_str()) && !fsync(directory);
  if (directory >= 0 && close(directory)) ok = false;
  snapshotValue_.clear();
  wipe(snapshotBytes_.data(), snapshotBytes_.size());
  snapshotBytes_.clear();
  if (!ok) LOG_ERR("PROGRESS", "Native position publication unavailable");
  return ok;
}
bool Progress::capture(const wire::Value& args, wire::Id input, bool override, bool direct) {
  auto percentage = args.num(args.get(input, "percentage"), -1);
  auto position = args.str(args.get(input, "position"));
  if (percentage < 0 || percentage > 1 || !std::isfinite(percentage) || position.size() > 4096) return false;
  double at = args.num(args.get(input, "captured_at"), wallClock());
  if (at <= 0 || at > 9007199254740991.0 || std::floor(at) != at) return false;
  payload_.clear();
  auto n = payload_.object();
  for (auto key : {"percentage", "position", "page", "moment", "turn_at", "finished", "released", "automatic",
                   "summary", "stats_id", "current"}) {
    auto v = args.get(input, key);
    if (v) payload_.set(n, key, payload_.copy(args, v));
  }
  payload_.set(n, "captured_at", payload_.number(at));
  payload_.set(n, "path", payload_.text(path_));
  payload_.set(n, "document", payload_.text(document_));
  payload_.set(n, "revision", payload_.text(hex(source_.revision.bytes.data(), 32)));
  payload_.set(n, "book", payload_.text(hex(source_.book.bytes.data(), 16)));
  payload_.set(n, "edition", payload_.text(hex(source_.edition.bytes.data(), 16)));
  payload_.set(n, "override", payload_.boolean(override));
  payload_.set(n, "direct", payload_.boolean(direct));
  std::string bytes;
  if (!payload_.encode(n, bytes, false, storage::LifecycleJournal::MaxPayload)) return false;
  uint64_t id = 0;
  storage::JournalEntry entry;
  entry.adapter = "reader-sync-v1";
  entry.owner = account_;
  entry.document = document_;
  entry.payload = bytes;
  entry.acknowledged = 15;
  // Duplicate pending captures after a lost IPC reply reuse one durable intent.
  uint64_t cursor = 0;
  storage::JournalEntry old;
  for (;;) {
    auto found = journal_.next(entry.adapter, entry.owner, cursor, cursor);
    if (found == storage::JournalResult::NotFound) break;
    if (found != storage::JournalResult::Ok ||
        journal_.read(cursor, old, bindingScratch_.data(), bindingScratch_.size()) != storage::JournalResult::Ok)
      return false;
    if (old.document == entry.document && old.payload == entry.payload)
      return storage::FilePublish::syncParent("/progress");
  }
  // Receipt only after the existing complete-generation durable commit.
  if (journal_.enqueue(entry, id) != storage::JournalResult::Ok) return false;
  if (override) {
    storage::PositionStore store(paths_.paths());
    PositionSync sync(store, record_);
    storage::PositionValue here;
    here.present = here.percentagePresent = true;
    here.percentage = percentage;
    here.at = at;
    here.raw = position;
    here.kind = 2;
    here.version = 1;
    if (sync.overrideHere(here) != PositionResult::Saved) return false;
    if (!loadRecord()) return false;
    publishSnapshot();
    return true;
  }
  publishSnapshot();
  return true;
}
PhaseOutcome Progress::phaseCall(void* raw, const SyncWriterToken& t, const PhaseRequest& r) {
  return static_cast<Progress*>(raw)->phase(t, r);
}
PhaseOutcome Progress::phase(const SyncWriterToken& token, const PhaseRequest& request) {
  if (request.phase != storage::LifecyclePhase::Progress) return PhaseOutcome::Unavailable;
  auto input = payload_.parse(request.entry.payload);
  if (!input) return PhaseOutcome::Unavailable;
  auto doc = payload_.str(payload_.get(input, "document"));
  auto path = payload_.str(payload_.get(input, "path"));
  if (!bind(doc, path) || payload_.str(payload_.get(input, "revision")) != hex(source_.revision.bytes.data(), 32))
    return PhaseOutcome::Unavailable;
  if (payload_.str(payload_.get(input, "book")) != hex(source_.book.bytes.data(), 16) ||
      payload_.str(payload_.get(input, "edition")) != hex(source_.edition.bytes.data(), 16))
    return PhaseOutcome::Unavailable;
  wc_Sha256 proofHash{};
  std::array<uint8_t, 32> digest{};
  if (wc_InitSha256(&proofHash)) return PhaseOutcome::Unavailable;
  bool hashed = !wc_Sha256Update(&proofHash, reinterpret_cast<const uint8_t*>(request.entry.payload.data()),
                                 request.entry.payload.size()) &&
                !wc_Sha256Final(&proofHash, digest.data());
  wc_Sha256Free(&proofHash);
  if (!hashed) return PhaseOutcome::Unavailable;
  memcpy(ackProof_.data(), "KPA1", 4);
  memcpy(ackProof_.data() + 4, digest.data(), digest.size());
  auto proof = std::string_view(ackProof_.data(), ackProof_.size());
  if (!request.entry.checkpoint.empty()) {
    if (request.entry.checkpoint != proof) return PhaseOutcome::Uncertain;
    // This checkpoint was durably written only after the transport's confirmed
    // PUT reply. It proves this immutable intent, unlike remote GET equality.
    ProgressPoint delivered;
    delivered.present = delivered.percentageKnown = true;
    delivered.percentage = payload_.num(payload_.get(input, "percentage"));
    delivered.at = payload_.num(payload_.get(input, "captured_at"));
    delivered.position = payload_.str(payload_.get(input, "position"));
    if (record_.remote.at <= delivered.at && record_.overridePlace.at <= delivered.at) {
      storage::PositionStore store(paths_.paths());
      PositionSync policy(store, record_);
      if (policy.sent(valueOf(delivered), payload_.flag(payload_.get(input, "override"))) != PositionResult::Saved)
        return PhaseOutcome::Uncertain;
    }
    publishSnapshot();
    return PhaseOutcome::Confirmed;
  }
  ProgressPoint remote;
  if (library_.adapter().progress(token, doc, remote, false, false) != ProgressExchange::Confirmed)
    return request.reconcile ? PhaseOutcome::Uncertain : PhaseOutcome::NotCommitted;
  storage::PositionStore store(paths_.paths());
  PositionSync sync(store, record_);
  if (sync.observe({"reader-sync-v1", account_}, source_, valueOf(remote)) != PositionResult::Saved || !loadRecord())
    return PhaseOutcome::Uncertain;
  storage::PositionStore currentStore(paths_.paths());
  PositionSync current(currentStore, record_);
  auto fraction = payload_.num(payload_.get(input, "percentage"), -1);
  auto capturedAt = payload_.num(payload_.get(input, "captured_at"));
  bool override = payload_.flag(payload_.get(input, "override"));
  // Never replay a request whose remote commit is unknown. GET equality is not
  // proof and cannot authorize overwriting a newer remote position.
  if (request.reconcile) return PhaseOutcome::Uncertain;
  if (!override && remote.at > capturedAt) return PhaseOutcome::NotCommitted;
  if (override && (!record_.overridePlace.present || record_.overridePlace.at != capturedAt ||
                   record_.overridePlace.percentage != fraction ||
                   record_.overridePlace.raw != payload_.str(payload_.get(input, "position"))))
    return PhaseOutcome::NotCommitted;
  if (!override) {
    PositionInput geometry;
    geometry.local = fraction * 100;
    geometry.tolerance = 1;
    geometry.percentOnly = true;
    if (record_.remote.percentagePresent) geometry.remote = record_.remote.percentage * 100;
    if (record_.marker.percentagePresent)
      geometry.marker = PositionMarker{record_.marker.at, record_.marker.percentage * 100};
    geometry.turnAt = payload_.num(payload_.get(input, "turn_at"));
    geometry.finished = payload_.flag(payload_.get(input, "finished"));
    geometry.released = payload_.flag(payload_.get(input, "released"));
    PositionDecision decision{};
    PositionApply applied{};
    if (current.evaluate(record_.token, geometry, payload_.str(payload_.get(input, "moment")), decision, applied) !=
        PositionResult::Saved)
      return PhaseOutcome::NotCommitted;
    // A fresh, never-dispatched snapshot already at the observed place is a
    // policy no-op. Retaining it would block all later reader captures. This
    // branch is after the reconcile rejection: GET equality never acknowledges
    // a write with an unknown outcome.
    if (decision.action == PositionAction::Same) return PhaseOutcome::Confirmed;
    if (!current.mayDeliver(fraction, capturedAt)) return PhaseOutcome::NotCommitted;
  }
  ProgressPoint desired;
  desired.present = desired.percentageKnown = true;
  desired.percentage = fraction;
  desired.at = capturedAt;
  desired.position = payload_.str(payload_.get(input, "position"));
  auto result = library_.adapter().progress(token, doc, desired, true, false);
  if (result == ProgressExchange::NotCommitted) return PhaseOutcome::NotCommitted;
  if (result != ProgressExchange::Confirmed) return PhaseOutcome::Uncertain;
  if (!request.confirmedCheckpoint) return PhaseOutcome::Uncertain;
  *request.confirmedCheckpoint = proof;
  return PhaseOutcome::Checkpointed;
}
wire::Id Progress::drain(wire::Value& out, bool online) {
  auto n = out.object();
  if (online && !library_.transportBusy())
    for (unsigned i = 0; i < 64; ++i) {
      auto result = owner_->step();
      if (result != SyncResult::Advanced && result != SyncResult::Completed) {
        if (result == SyncResult::Uncertain) out.set(n, "error", out.text("uncertain"));
        break;
      }
    }
  uint64_t id = 0;
  unsigned remaining = 0;
  storage::JournalResult result;
  while ((result = journal_.next("reader-sync-v1", account_, id, id)) == storage::JournalResult::Ok) ++remaining;
  if (result != storage::JournalResult::NotFound) return error(out, "storage");
  out.set(n, "remaining", out.number(remaining));
  return n;
}
void Progress::retry() {
  if (active_ && account_ == library_.owner() && !library_.transportBusy()) {
    auto result = owner_->step();
    (void)result;
  }
}
wire::Id Progress::command(std::string_view op, const wire::Value& args, wire::Id input, wire::Value& out) {
  if (op == "sync.activate") {
    if (!args.flag(args.get(input, "quiesced")) || args.str(args.get(input, "epoch")).empty())
      return error(out, "invalid");
    auto epoch = args.str(args.get(input, "epoch"));
    if (readerEpoch_ != epoch) {
      activePath_.clear();
      activeDocument_.clear();
      readerEpoch_ = epoch;
    }
    if (!activate()) return error(out, "unavailable");
    auto n = out.object();
    out.set(n, "ok", out.boolean(true));
    out.set(n, "imported", out.number(0));
    return n;
  }
  if (!active_ || account_ != library_.owner()) return error(out, "writer-active");
  if (op == "sync.drain") return drain(out, args.flag(args.get(input, "online"), true));
  auto doc = args.str(args.get(input, "document"));
  auto path = args.str(args.get(input, "path"));
  if (op == "sync.read" && path.empty()) {
    if (!documentValid(doc)) return error(out, "invalid");
    struct Context {
      Progress* self;
      std::string_view document;
      ProgressPoint point;
    } context{this, doc, {}};
    auto work = [](const SyncWriterToken& token, void* raw) {
      auto& c = *static_cast<Context*>(raw);
      return c.self->library_.adapter().progress(token, c.document, c.point, false, false) ==
             ProgressExchange::Confirmed;
    };
    if (library_.transportBusy() || !owner_->inspect(work, &context)) return error(out, "unavailable");
    return readPoint(out, valueOf(context.point));
  }
  if (path.empty() && doc == activeDocument_) path = activePath_;
  if (!bind(doc, path)) return error(out, "source-unavailable");
  if ((op == "sync.capture" || op == "sync.pull" || op == "sync.override") &&
      args.flag(args.get(input, "current"), true)) {
    activePath_ = path_;
    activeDocument_ = document_;
  }
  if (op == "sync.write" || op == "sync.capture" || op == "sync.override") {
    if (!capture(args, input, op == "sync.override", op == "sync.write")) return error(out, "storage");
    if (op == "sync.write") return drain(out, true);
    if (args.flag(args.get(input, "online"), true) && !library_.transportBusy()) pull();
    auto n = out.object();
    out.set(n, "queued", out.boolean(true));
    out.set(n, "document", out.text(doc));
    out.set(n, "snapshot", snapshot(out));
    return n;
  }
  if (op == "sync.read" || op == "sync.pull") {
    if (library_.transportBusy() || !pull()) return error(out, "unavailable");
    if (op == "sync.read") {
      return readPoint(out, record_.remote);
    }
    auto n = out.object();
    out.set(n, "document", out.text(doc));
    out.set(n, "snapshot", snapshot(out));
    return n;
  }
  if (op == "sync.verify.next") {
    return out.object();
  }
  // KOReader locators remain opaque. No cross-edition range verification is
  // offered; accepting a fabricated verification would authorize a wrong move.
  if (op == "sync.verify.result") return error(out, "stale");
  if (op == "sync.decide" || op == "sync.answer") {
    if (args.str(args.get(input, "token")) != viewToken() || !record_.token) {
      auto n = out.object();
      out.set(n, "stale", out.boolean(true));
      return n;
    }
    storage::PositionStore store(paths_.paths());
    PositionSync sync(store, record_);
    if (op == "sync.answer") {
      bool yes = args.flag(args.get(input, "yes"));
      if (sync.answer(record_.token, yes) != PositionResult::Saved) return error(out, "stale");
      publishSnapshot();
      auto n = out.object();
      out.set(n, "move", out.boolean(yes));
      out.set(n, "remote", point(out, record_.remote));
      out.set(n, "token", out.text(viewToken()));
      return n;
    }
    PositionInput geometry;
    geometry.local = args.num(args.get(input, "page"));
    geometry.tolerance = args.num(args.get(input, "tolerance"), 1);
    auto remote = args.get(input, "remote_page");
    if (remote) geometry.remote = args.num(remote);
    auto marker = args.get(input, "marker_page");
    if (marker) geometry.marker = PositionMarker{record_.marker.at, args.num(marker)};
    geometry.turnAt = args.num(args.get(input, "turn_at"));
    geometry.finished = args.flag(args.get(input, "finished"));
    geometry.released = args.flag(args.get(input, "released"));
    geometry.percentOnly = args.flag(args.get(input, "percent_only"));
    PositionDecision decision{};
    PositionApply applied{};
    PositionMode mode;
    mode.automatic = args.flag(args.get(input, "automatic"), true);
    if (sync.evaluate(record_.token, geometry, args.str(args.get(input, "moment")), decision, applied, mode) !=
        PositionResult::Saved)
      return error(out, "storage");
    publishSnapshot();
    static constexpr const char* actions[] = {"same", "take", "follow", "push", "hold", "stay", "override"};
    static constexpr const char* applications[] = {"no", "now", "ask", "wake"};
    auto n = out.object();
    out.set(n, "decision", out.text(actions[unsigned(decision.action)]));
    out.set(n, "applied", out.text(applications[unsigned(applied)]));
    out.set(n, "remote", point(out, record_.remote));
    out.set(n, "token", out.text(viewToken()));
    out.set(n, "document", out.text(doc));
    return n;
  }
  return error(out, "unsupported");
}
}  // namespace booksync::posix
