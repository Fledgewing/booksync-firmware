// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeDelivery.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <optional>

#include "LifecycleProgress.h"
#include "LifecycleState.h"
#include "booksync/services/SyncOwner.h"
namespace booksync::server {
namespace {
bool nativeSample(const storage::JournalEntry& entry, std::string_view& bytes, reader::Sample& sample) {
  auto checkpoint = entry.checkpoint;
  std::string_view matched;
  if (checkpoint.substr(0, 4) == "BSP1") {
    ProgressValues progress;
    if (!LifecycleProgress::decode(checkpoint, matched, progress)) return false;
    checkpoint = matched;
  } else if (checkpoint.substr(0, 4) == "BSS1") {
    StateValues state;
    if (!LifecycleState::decode(checkpoint, matched, state)) return false;
    checkpoint = matched;
  }
  if (checkpoint.substr(0, 4) != "BSC2") {
    MatchCheckpoint match;
    if (!LifecycleMatch::decode(checkpoint, match)) return false;
    checkpoint = match.native;
  }
  bool closed = false;
  if (!reader::Capture::decode(checkpoint, sample, closed) || !closed) return false;
  bytes = checkpoint;
  return true;
}
uint64_t get(const char* p) {
  uint64_t n = 0;
  for (unsigned i = 0; i < 8; ++i) n |= uint64_t(uint8_t(p[i])) << (8 * i);
  return n;
}
void put(char* p, uint64_t n) {
  for (unsigned i = 0; i < 8; ++i) p[i] = char(n >> (8 * i));
}
// One local proof per original native open. The complete payload/sample and
// scope are retained; a filename/native number alone grants no delivery proof.
struct Promotion {
  storage::ScopeView scope;
  uint64_t native;
  std::array<std::array<char, 128>, 3> paths{};
  std::optional<storage::LifecycleJournal> journal;
  std::array<char, SyncOwner::ScratchBytes> scratch{};
  std::array<char, 161> marker{};
  storage::JournalEntry saved{};
  bool ready = false, done = false;
  uint64_t child = 0;
  Promotion(storage::ScopeView s, uint64_t id) : scope(s), native(id) {
    char number[24];
    std::snprintf(number, sizeof(number), "%llu", static_cast<unsigned long long>(native));
    storage::Revision digest;
    if (!native || !storage::SourceFile::lookupDigest({scope.server, scope.account, number}, digest)) return;
    constexpr char hex[] = "0123456789abcdef";
    char key[65]{};
    for (size_t i = 0; i < 32; ++i) {
      key[i * 2] = hex[digest.bytes[i] >> 4];
      key[i * 2 + 1] = hex[digest.bytes[i] & 15];
    }
    std::snprintf(paths[0].data(), paths[0].size(), "/.booksync/promotion-%s.journal", key);
    for (size_t i = 1; i < 3; ++i)
      std::snprintf(paths[i].data(), paths[i].size(), "%s%s", paths[0].data(), i == 1 ? ".tmp" : ".bak");
    journal.emplace(storage::PublishPaths{paths[0].data(), paths[1].data(), paths[2].data()},
                    storage::JournalLimits{16384, 1});
    ready = journal->recover() == storage::JournalResult::Ok;
  }
  storage::JournalResult load(const storage::JournalEntry& source, std::string_view sample) {
    if (!ready) return storage::JournalResult::RecoveryRequired;
    if (!journal->pending())
      return Storage.exists(paths[0].data()) || Storage.exists(paths[2].data())
                 ? storage::JournalResult::RecoveryRequired
                 : storage::JournalResult::NotFound;
    if (journal->read(1, saved, scratch.data(), scratch.size()) != storage::JournalResult::Ok ||
        saved.adapter != scope.server || saved.owner != scope.account || saved.document != "native-promotion" ||
        saved.payload != source.payload || saved.checkpoint.size() != marker.size() ||
        saved.checkpoint.substr(0, 4) != "BPD1" || get(saved.checkpoint.data() + 12) != native ||
        uint8_t(saved.checkpoint[20]) > 1 || saved.checkpoint.substr(21) != sample)
      return storage::JournalResult::RecoveryRequired;
    std::memcpy(marker.data(), saved.checkpoint.data(), marker.size());
    child = get(marker.data() + 4);
    done = marker[20];
    return child ? storage::JournalResult::Ok : storage::JournalResult::RecoveryRequired;
  }
  bool create(const storage::JournalEntry& source, std::string_view sample, uint64_t target) {
    if (!ready || !target || sample.size() != 140 || journal->pending()) return false;
    std::memcpy(marker.data(), "BPD1", 4);
    put(marker.data() + 4, target);
    put(marker.data() + 12, native);
    marker[20] = 0;
    std::memcpy(marker.data() + 21, sample.data(), sample.size());
    uint64_t id = 0;
    return journal->enqueue(
               {0, scope.server, scope.account, "native-promotion", source.payload, {marker.data(), marker.size()}},
               id) == storage::JournalResult::Ok;
  }
  bool finish(const storage::JournalEntry& source) {
    if (source.id != child || source.acknowledged != storage::LifecycleJournal::AllPhases || source.attempting)
      return false;
    if (done) return true;
    marker[20] = 1;
    return journal->checkpoint(1, {marker.data(), marker.size()}) == storage::JournalResult::Ok;
  }
};
}  // namespace
bool NativeDelivery::promote(const storage::JournalEntry& source) {
  auto& opened = workspace_.opened;
  if (source.document != "native-source") return true;
  if (!reader::Capture::decodeOpen(source.payload, opened)) return false;
  if (!opened.bound || opened.inspection || opened.binding.scope != scope_) return true;
  auto& sample = workspace_.sample;
  auto& native = workspace_.native;
  if (!nativeSample(source, native, sample) || !sample.observedAt || sample.nativeOpen != source.id ||
      !pages_.available() || sample.pageEnd > pages_.count() || (pages_.capped() && sample.pageEnd == pages_.count()))
    return true;
  for (auto i = sample.pageBegin; i < sample.pageEnd; ++i) {
    auto& event = workspace_.event;
    if (!admitted_(context_) || pages_.read(i, event) != storage::JournalResult::Ok) return false;
    if ((event.flags & storage::PageEvent::Gap) && (!event.open || event.open == sample.nativeOpen)) return true;
  }
  auto file = makeUniqueNoThrow<storage::SourceFile>(
      storage::BindingView{scope_, {}, opened.path, opened.binding.source}, admitted_, context_);
  if (!file) return false;
  if (!file->verify(opened.binding.source, opened.path)) return true;
  auto mapping = makeUniqueNoThrow<Promotion>(scope_, sample.nativeOpen);
  if (!mapping) return false;
  auto childBytes = makeUniqueNoThrow<char[]>(SyncOwner::ScratchBytes);
  if (!childBytes) return false;
  const auto mapped = mapping->load(source, native);
  if (mapped == storage::JournalResult::Ok) {
    if (mapping->done) return true;
    auto& child = workspace_.child;
    return delivery_.read(mapping->child, child, childBytes.get(), SyncOwner::ScratchBytes) ==
               storage::JournalResult::Ok &&
           child.payload == source.payload;
  }
  if (mapped != storage::JournalResult::NotFound) return false;
  uint64_t id = 0, target = 0;
  storage::JournalResult next;
  // A cut may have published the child but not its mapping. Recover that exact
  // frozen child before admitting another enqueue or any owner step.
  while ((next = delivery_.next(scope_.server, scope_.account, id, id)) == storage::JournalResult::Ok) {
    auto& child = workspace_.child;
    auto& captured = workspace_.captured;
    auto& raw = workspace_.raw;
    if (delivery_.read(id, child, childBytes.get(), SyncOwner::ScratchBytes) != storage::JournalResult::Ok)
      return false;
    if (nativeSample(child, raw, captured) && captured.nativeOpen == sample.nativeOpen) {
      if (child.payload != source.payload || raw != native || target) return false;
      target = id;
    }
  }
  if (next != storage::JournalResult::NotFound) return false;
  if (!target &&
      delivery_.enqueue({0, scope_.server, scope_.account, source.document, source.payload, source.checkpoint},
                        target) != storage::JournalResult::Ok)
    return false;
  return mapping->create(source, native, target);
}
bool NativeDelivery::run(bool (*drain)(void*)) {
  if (!admitted_ || !admitted_(context_)) return false;
  auto records = makeUniqueNoThrow<storage::NativeRecords>();
  if (!records || !records->start() || !drain) return false;
  storage::JournalEntry source;
  storage::JournalResult next;
  while (admitted_(context_) &&
         (next = records->next(source, scratch_.data(), scratch_.size())) == storage::JournalResult::Ok) {
    if (!promote(source) || !drain(context_)) return false;
  }
  return admitted_(context_) && next == storage::JournalResult::NotFound;
}
bool NativeDelivery::beforeFinish(const storage::JournalEntry& entry) {
  if (!admitted_ || !admitted_(context_) || entry.adapter != scope_.server || entry.owner != scope_.account)
    return false;
  auto& opened = workspace_.opened;
  if (!reader::Capture::decodeOpen(entry.payload, opened)) return false;
  if (opened.inspection) return true;
  auto& sample = workspace_.sample;
  auto& native = workspace_.native;
  if (!nativeSample(entry, native, sample)) return false;
  auto mapping = makeUniqueNoThrow<Promotion>(scope_, sample.nativeOpen);
  return mapping && mapping->load(entry, native) == storage::JournalResult::Ok && mapping->finish(entry);
}
bool NativeDelivery::claims(const storage::SourceIdentity& source, void* provider,
                            bool (*archive)(void*, std::string_view)) {
  if (!admitted_ || !admitted_(context_)) return false;
  auto records = makeUniqueNoThrow<storage::NativeRecords>();
  if (!archive || !records || !records->start()) return false;
  storage::JournalEntry entry;
  storage::JournalResult next;
  while (admitted_(context_) &&
         (next = records->next(entry, scratch_.data(), scratch_.size())) == storage::JournalResult::Ok) {
    if (entry.document != "native-identity") continue;
    reader::IdentityClaim claim;
    if (!reader::IdentityClaimCodec::decode(entry.payload, claim)) return false;
    if (claim.scope == scope_ && claim.source == source && !archive(provider, entry.payload)) return false;
  }
  return admitted_(context_) && next == storage::JournalResult::NotFound;
}
}  // namespace booksync::server
