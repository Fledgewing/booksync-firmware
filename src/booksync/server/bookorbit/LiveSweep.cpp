// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "LiveSync.h"
#include "NativeProgress.h"
#include "NativeStateStore.h"
#include "booksync/services/Finish.h"
#include "booksync/services/SdIndexSource.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/LocalReading.h"
#include "booksync/storage/NativeArchive.h"
#include "booksync/storage/SourceAuthority.h"
namespace booksync::server {
namespace {
struct SweepFrame {
  storage::ScopeView scope;
  storage::SourceAuthority authority;
  storage::Revision route;
  storage::JournalEntry entry;
  reader::OpenCapture opened;
  MatchCheckpoint match;
  storage::IndexRecord row{};
  storage::SourceFile probe;
  storage::Revision actual{};
  storage::SourcePaths paths;
  storage::PositionRecord current{};
  std::unique_ptr<char[]> wireBytes{makeUniqueNoThrow<char[]>(PhaseHttp::ScratchBytes)};
  std::unique_ptr<char[]> positionBytes{makeUniqueNoThrow<char[]>(NativeStateStore::MaxBytes)};
  NativeStateStore stateStore;
  NativeStateDocument state{};
  PhaseHttp wire;
  SdIndexSource files;
  uint32_t saved = 0, matched = 0, failed = 0;
  SweepFrame(storage::PublishPaths authorityPaths, storage::ScopeView scope, storage::SourceFile::Closed closed,
             void* owner, HttpPort& port, const HttpLogin& login, std::string_view device,
             PhasePayload::Permitted permitted)
      : scope(scope),
        authority(authorityPaths),
        probe(closed, owner),
        stateStore(paths.paths(), positionBytes.get(), NativeStateStore::MaxBytes),
        wire(port, login, {device, {}}, wireBytes.get(), PhaseHttp::ScratchBytes, permitted) {}
  ProgressReply progress() {
    if (!paths.set(scope, row.source, ".position")) return {};
    storage::PositionStore store(paths.paths());
    if (store.load(scope, row.source, current, positionBytes.get(), NativeStateStore::MaxBytes) !=
        storage::PositionLoad::Ready)
      return {};
    const auto& v = current.remote;
    return {ProgressResult::Ok,
            {v.present, v.percentagePresent, v.percentage, v.at, v.raw, v.label, v.reset, v.browser}};
  }
  StateReply status() {
    if (!paths.set(scope, row.source, ".state")) return {};
    if (stateStore.load(scope, row.source, state) != NativeStateLoad::Ready) return {};
    return {StateResult::Ok, state.history};
  }
  bool publish(const StateValues& reply) {
    if (!paths.set(scope, row.source, ".state")) return false;
    const auto loaded = stateStore.load(scope, row.source, state);
    if (loaded != NativeStateLoad::Ready && loaded != NativeStateLoad::Missing) return false;
    state.history = reply;
    // The sweep publishes history only. Existing lifecycle handlers alone own
    // mutable protocol-local state; a read must not create an outgoing change.
    return stateStore.save(state);
  }
};
}  // namespace
bool LiveSync::backfill() {
  struct Backfill {
    storage::NativeRecords records;
    storage::LocalReading local;
    storage::JournalEntry entry;
    reader::OpenCapture open;
    reader::Sample sample;
  };
  auto frame = makeUniqueNoThrow<Backfill>();
  if (!frame || !frame->records.start()) {
    LOG_ERR("BSS", "Native display backfill unavailable");
    return false;
  }
  for (uint32_t seen = 0; seen < storage::Index::MaxBooks * 64; ++seen) {
    // Foreground navigation (Home's exit, reading) retires the admitted worker
    // and pauses the refresh. Like every other worker step, a canceled backfill
    // stops quietly; only an exhausted bound is an error.
    if (!workerPermitted(this)) return false;
    const auto next = frame->records.next(frame->entry, journalScratch_->data(), SyncOwner::ScratchBytes);
    if (next == storage::JournalResult::NotFound) return true;
    if (next != storage::JournalResult::Ok) return false;
    if (frame->entry.document != "native-source") continue;
    bool closed = false;
    if (!reader::Capture::decodeOpen(frame->entry.payload, frame->open)) return false;
    if (!frame->open.bound || frame->open.inspection || frame->open.binding.scope != scope_.scopeTokens()) continue;
    if (!reader::Capture::decode(frame->entry.checkpoint, frame->sample, closed) || !frame->sample.pages) continue;
    if (!frame->local.save(scope_.scopeTokens(), frame->open.binding.source,
                           {frame->sample.observedAt, frame->sample.page, frame->sample.pages,
                            frame->sample.totalSeconds, frame->sample.hasStats, frame->sample.nativeOpen}))
      return false;
  }
  LOG_ERR("BSS", "Native display backfill capacity exceeded");
  return false;
}
bool LiveSync::sweep() {
  // No local book means no progress/state payload to decode. Probe with small
  // metadata first, then retire it before reserving either large payload.
  struct Probe {
    SdIndexSource files;
    storage::IndexRecord row{};
    ~Probe() { files.close(); }
  };
  {
    CopyWorkspace<Probe> probe;
    if (!probe.init() || !probe->files.start()) return false;
    const auto source = probe->files.source();
    ScanStep step;
    do {
      if (!workerPermitted(this)) return false;
      step = source.next(source.context, probe->row);
    } while (step == ScanStep::Skip);
    if (step == ScanStep::End) return true;
    if (step != ScanStep::Record) return false;
  }
  // Two reusable 32/24-KiB payload buffers stay separate to avoid a large
  // contiguous C3 allocation. Lifecycle phase buffers have already retired.
  // Allocate once for the sweep; no per-book client or payload heap.
  auto frame = makeUniqueNoThrow<SweepFrame>(authorityPaths_.publicationPaths(), scope_.scopeTokens(), workerPermitted,
                                             this, http_, login_, request_.device, request_.permitted);
  if (!frame || !frame->wireBytes || !frame->positionBytes) {
    LOG_ERR("BSS", "Read-only sweep workspace unavailable");
    return false;
  }
  if (!frame->files.start()) return false;
  auto& wire = frame->wire;
  memo_.workspace(frame->wireBytes.get(), PhaseHttp::ScratchBytes);
  SyncOwner owner(*journal_, adapter_, scope_.server.data(), scope_.account.data(), journalScratch_->data(),
                  SyncOwner::ScratchBytes);
  if (owner.activate() != SyncResult::Ready) return false;
  struct Work {
    LiveSync& self;
    SweepFrame& frame;
    PhaseHttp& wire;
  };
  Work work{*this, *frame, wire};
  const auto run = [](const SyncWriterToken& token, void* raw) {
    auto& work = *static_cast<Work*>(raw);
    auto& self = work.self;
    auto& f = work.frame;
    auto files = f.files.source();
    for (uint32_t traversed = 0; self.workerPermitted(&self) && f.saved < storage::Index::MaxBooks; ++traversed) {
      const auto step = files.next(files.context, f.row);
      if (step == ScanStep::End) return true;
      if (step == ScanStep::Error) return false;
      if (step != ScanStep::Record) continue;
      ++f.saved;
      if (!f.probe.fingerprint(f.row.path.data(), f.actual) ||
          !storage::SourceFile::lookupDigest(
              {f.scope.server,
               f.scope.account,
               f.row.path.data(),
               {reinterpret_cast<const char*>(f.actual.bytes.data()), f.actual.bytes.size()}},
              f.route)) {
        ++f.failed;
        continue;
      }
      constexpr char hex[] = "0123456789abcdef";
      for (size_t i = 0; i < f.route.bytes.size(); ++i) {
        self.sourceKey_[i * 2] = hex[f.route.bytes[i] >> 4];
        self.sourceKey_[i * 2 + 1] = hex[f.route.bytes[i] & 15];
      }
      self.sourceKey_.back() = 0;
      if (!self.authorityPaths_.set("/.booksync/source-", self.sourceKey_.data(), ".authority")) return false;
      if (!f.authority.load(f.scope, f.actual, f.row.source)) continue;
      if (!f.paths.set(f.scope, f.row.source, ".matched")) return false;
      storage::LifecycleJournal receipt(f.paths.paths(), {16384, 1});
      if (receipt.recover() != storage::JournalResult::Ok) {
        ++f.failed;
        continue;
      }
      if (!receipt.pending()) continue;
      if (receipt.read(1, f.entry, self.journalScratch_->data(), SyncOwner::ScratchBytes) !=
              storage::JournalResult::Ok ||
          f.entry.adapter != f.scope.server || f.entry.owner != f.scope.account ||
          !reader::Capture::decodeOpen(f.entry.payload, f.opened) ||
          !LifecycleMatch::decode(f.entry.checkpoint, f.match) || !f.opened.bound ||
          f.opened.binding.scope != f.scope || f.opened.path != f.row.path.data() ||
          f.opened.binding.source != f.row.source || f.match.source != f.row.source) {
        ++f.failed;
        continue;
      }
      ++f.matched;
      const auto hash = f.match.hash;
      MemoProgress progress(
          work.wire, self.memo_, f.row.source, [](void* raw) { return static_cast<SweepFrame*>(raw)->progress(); }, &f);
      const auto reply = progress.exchange(token, {hash, false, 0, {}, 0}, false);
      bool good = reply.result == ProgressResult::Ok && self.workerPermitted(&self);
      if (good) {
        if (!f.paths.set(self.scope_.scopeTokens(), f.row.source, ".position")) return false;
        storage::PositionStore projection(f.paths.paths());
        const auto loaded = projection.load(self.scope_.scopeTokens(), f.row.source, f.current, f.positionBytes.get(),
                                            NativeStateStore::MaxBytes);
        if (loaded == storage::PositionLoad::Missing) {
          f.current = {};
          f.current.scope = self.scope_.scopeTokens();
          f.current.source = f.row.source;
        } else if (loaded != storage::PositionLoad::Ready)
          good = false;
        if (good)
          good = NativeProgress::observe(self.scope_.scopeTokens(), f.row.source, reply.values, projection, f.current);
        if (good && reply.values.present && reply.values.percentagePresent && reply.values.percentage == 1)
          good = self.workerPermitted(&self) && observeIncomingCompletion(f.row.path.data());
      }
      if (good && !self.memo_.save(f.row.source, true, "projection")) good = false;
      if (!good) ++f.failed;
      if (!self.workerPermitted(&self)) return false;
      MemoState state(
          work.wire, self.memo_, f.row.source, [](void* raw) { return static_cast<SweepFrame*>(raw)->status(); }, &f);
      const auto status = state.exchange(token, {hash}, false);  // No status/rating/review mutation fields.
      if (status.result != StateResult::Ok || !self.workerPermitted(&self)) {
        ++f.failed;
        continue;
      }
      std::string_view memo;
      const bool published = self.memo_.load(f.row.source, false, memo) && memo == "projection";
      if (!published && !f.publish(status.values)) {
        ++f.failed;
        continue;
      }
      const bool finished = status.values.statusKnown && status.values.status == "finished";
      if (!self.memo_.save(f.row.source, false, "projection")) {
        ++f.failed;
        continue;
      }
      if (finished && (!self.workerPermitted(&self) || !observeIncomingCompletion(f.row.path.data()))) ++f.failed;
    }
    return self.workerPermitted(&self);
  };
  const bool complete = owner.inspect(run, &work);
  frame->files.close();
  LOG_INF("BSS", "Read-only sweep: saved=%u matched=%u unmatched-skipped=%u failures=%u", frame->saved, frame->matched,
          frame->saved > frame->matched ? frame->saved - frame->matched : 0, frame->failed);
  return complete && !frame->failed;
}
}  // namespace booksync::server
