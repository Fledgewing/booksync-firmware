// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <utility>

#include "booksync/server/bookorbit/PhaseHttp.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/Worker.h"
namespace phase_http_scenario {
using namespace booksync;
using namespace booksync::server;
bool permitted() { return networkAdmission().permitted(); }
struct Driver final : ServerAdapter {
  HttpLogin login;
  std::unique_ptr<char[]> arena;
  PhaseHttp wire;
  storage::LifecycleJournal journal{
      {"/.booksync/phase.probe", "/.booksync/phase.probe.tmp", "/.booksync/phase.probe.bak"}};
  std::array<char, SyncOwner::ScratchBytes> journalScratch{};
  SyncOwner owner{
      journal, *this, "synthetic-service", "synthetic-account", journalScratch.data(), journalScratch.size()};
  std::string_view mode, hash;
  bool passed = false;
  PhaseOutcome fail(const char* phase) {
    std::printf("Phase probe stopped: %s status=%d\n", phase, wire.lastStatus());
    return PhaseOutcome::Unavailable;
  }
  unsigned rows = 0;
  Driver(std::unique_ptr<char[]> scratch, std::string_view scenario, std::string_view document)
      : arena(std::move(scratch)),
        wire(deviceHttpPort(), login, {"booksync-f46-simulator", {}}, arena.get(), PhaseHttp::ScratchBytes, permitted),
        mode(scenario),
        hash(document) {}
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  PhaseOutcome syncPhase(const SyncWriterToken& token, const PhaseRequest&) override {
    const auto match = wire.check(token, {hash}, false);
    if (mode == "auth") {
      passed = match.result == MatchResult::Unavailable && (wire.lastStatus() == 401 || wire.lastStatus() == 403);
      return PhaseOutcome::Unavailable;
    }
    if (mode == "offline" || mode == "truncated") {
      passed = match.result != MatchResult::Ok;
      return PhaseOutcome::Uncertain;
    }
    if (match.result != MatchResult::Ok || match.count != 1 || !match.rows) return fail("match");
    const uint64_t book = match.rows[0].bookId, file = match.rows[0].bookFileId;
    const StatsEvent event{0, 1546300801, 1, 100};
    if (wire.upload(token, {hash, file, &event, 1}, false).result != StatsResult::Ok) return fail("stats");
    for (auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark}) {
      const auto reply = wire.exchange(token, kind, hash, {}, false, false);
      if (reply.result != MatchResult::Ok || reply.count > LifecycleAnnotations::MaxRemoteChanges)
        return fail("exchange");
      for (size_t i = 0; i < reply.count; ++i) {
        const auto* change = reply.reader ? reply.reader->at(i) : nullptr;
        if (!change || !change->row.serverId) return fail("reply row");
        ++rows;
      }
      // No native application is claimed by this protocol probe. Exercise the real
      // ACK route with an empty receipt set; durable/native application is F46c2.
      if (wire.acknowledge(token, kind, hash, {}) != MatchResult::Ok) return fail("ack");
    }
    StateQuery state{hash};
    if (mode == "drop-state") {
      state.status = "complete";
      state.statusModified = "2024-01-03";
      const auto result = wire.exchange(token, state, false);
      if (result.result != StateResult::Uncertain) return PhaseOutcome::Unavailable;
      passed = wire.exchange(token, state, true).result == StateResult::Uncertain;
      return PhaseOutcome::Uncertain;
    }
    if (wire.exchange(token, state, false).result != StateResult::Ok) return fail("state");
    if (wire.exchange(token, ProgressQuery{hash}, false).result != ProgressResult::Ok) return fail("progress fetch");
    if (wire.exchange(token, ProgressQuery{hash, true, 0.5, "/raw/synthetic/place", 1546300802}, false).result !=
        ProgressResult::Ok)
      return fail("progress deliver");
    if (wire.finishDetail(token, book).result != MatchResult::Ok ||
        wire.finishStatus(token, book, ReadingStatus::Finished) != MatchResult::Ok ||
        wire.finishRating(token, book, 4) != MatchResult::Ok)
      return fail("finish operations");
    const auto final = wire.finishDetail(token, book);
    passed = final.result == MatchResult::Ok && final.value.status == ReadingStatus::Finished &&
             final.value.ratingKnown && final.value.rating == 4;
    return passed ? PhaseOutcome::Confirmed : fail("final state");
  }
  bool run() {
    const auto recovery = journal.recover();
    if (recovery != storage::JournalResult::Ok) {
      std::printf("Phase probe journal recovery=%u\n", unsigned(recovery));
      return false;
    }
    uint64_t id = 0;
    const auto enqueued =
        journal.enqueue({0, "synthetic-service", "synthetic-account", "synthetic-document", "wire-probe", {}}, id);
    if (enqueued != storage::JournalResult::Ok) {
      std::printf("Phase probe enqueue=%u\n", unsigned(enqueued));
      return false;
    }
    const auto activated = owner.activate();
    if (activated != SyncResult::Ready) {
      std::printf("Phase probe activate=%u\n", unsigned(activated));
      return false;
    }
    const auto result = owner.step();
    std::printf("Phase probe owner result=%u passed=%u\n", unsigned(result), unsigned(passed));
    return passed;
  }
};
inline void run() {
  const char* mode = std::getenv("BOOKSYNC_PHASE_HTTP_SCENARIO");
  if (!mode) return;
  const char *origin = std::getenv("BOOKSYNC_PHASE_ORIGIN"), *user = std::getenv("BOOKSYNC_PHASE_USER"),
             *key = std::getenv("BOOKSYNC_PHASE_KEY"), *hash = std::getenv("BOOKSYNC_PHASE_HASH");
  // Reusable borrowed row storage exceeds the worker stack. The driver owns the
  // fallible allocation for this single isolated process and frees it on return.
  auto scratch = makeUniqueNoThrow<char[]>(PhaseHttp::ScratchBytes);
  auto driver = scratch ? makeUniqueNoThrow<Driver>(std::move(scratch), mode, hash ? hash : "") : nullptr;
  bool ok = driver && origin && user && key && hash && std::strlen(origin) < driver->login.origin.size() &&
            std::strlen(user) < driver->login.user.size() && std::strlen(key) == 32;
  if (ok) {
    std::strcpy(driver->login.origin.data(), origin);
    std::strcpy(driver->login.user.data(), user);
    std::strcpy(driver->login.secret.data(), key);
    driver->login.owner = 1;
  }
  ok = ok && (Storage.mkdir("/.booksync") || Storage.exists("/.booksync"));
  auto& admission = networkAdmission();
  admission.setReading(false);
  const auto admitted = ok ? admission.begin(TAILNET_JOB_CATALOG) : AdmissionResult::Reading;
  if (admitted != AdmissionResult::Admitted)
    std::printf("Phase probe admission=%u inputs=%u\n", unsigned(admitted), unsigned(ok));
  ok = ok && admitted == AdmissionResult::Admitted;
  struct Context {
    Driver* driver;
    bool ok = false;
  } context{driver.get()};
  if (ok)
    ok = startNetworkWorker(
        [](void* raw) {
          auto& ctx = *static_cast<Context*>(raw);
          ctx.ok = ctx.driver->run();
        },
        &context);
  while (ok && !pollNetworkWorker()) std::this_thread::yield();
  ok = ok && context.ok;
  const bool finished = admission.finish();
  ok = ok && finished;
  driver.reset();
  std::puts(ok ? "BookSync phase HTTP scenario PASS" : "BookSync phase HTTP scenario FAIL");
  std::fflush(nullptr);
  std::_Exit(ok ? 0 : 1);
}
}  // namespace phase_http_scenario
