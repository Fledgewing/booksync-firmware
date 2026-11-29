// SPDX-License-Identifier: GPL-3.0-or-later
#include "DustCapture.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>
namespace booksync {
namespace {
constexpr std::string_view Adapter = "native", Owner = "local-unbound", Epoch = "native-dust-session",
                           Claim = "native-dust-file";
void dustPut(char* out, uint64_t value, unsigned width) {
  for (unsigned i = 0; i < width; ++i) out[i] = static_cast<char>(value >> (8 * i));
}
uint64_t dustGet(const char* in, unsigned width) {
  uint64_t value = 0;
  for (unsigned i = 0; i < width; ++i) value |= uint64_t(static_cast<uint8_t>(in[i])) << (8 * i);
  return value;
}
bool dustNonceKnown(const std::array<uint8_t, 16>& nonce) {
  return std::any_of(nonce.begin(), nonce.end(), [](uint8_t b) { return b != 0; });
}
uint64_t dustPathHash(std::string_view path) {
  uint64_t h = 14695981039346656037ull;
  for (unsigned char byte : path) {
    h ^= byte;
    h *= 1099511628211ull;
  }
  return h;
}
}  // namespace
namespace {
uint32_t dustSleepChecksum(const DustSleepProof& value) {
  uint32_t checksum = 2166136261u;
  auto add = [&](uint8_t byte) { checksum = (checksum ^ byte) * 16777619u; };
  for (unsigned i = 0; i < 8; ++i) {
    add(static_cast<uint8_t>(value.session >> (8 * i)));
    add(static_cast<uint8_t>(value.generation >> (8 * i)));
  }
  for (auto byte : value.nonce) add(byte);
  return checksum;
}
}  // namespace
DustSleepProof makeDustSleepProof(DustProof proof) {
  DustSleepProof retained;
  if (!proof.known || !proof.session || !proof.generation || !dustNonceKnown(proof.nonce)) return retained;
  retained.session = proof.session;
  retained.generation = proof.generation;
  std::memcpy(retained.nonce, proof.nonce.data(), 16);
  retained.checksum = dustSleepChecksum(retained);
  retained.marker = 0x42444531;
  return retained;
}
DustProof consumeDustSleepProof(DustSleepProof& retained, bool deepSleep) {
  DustProof proof;
  const auto marker = retained.marker;
  retained.marker = 0;
  if (!deepSleep || marker != 0x42444531 || !retained.session || !retained.generation ||
      retained.checksum != dustSleepChecksum(retained))
    return proof;
  proof.session = retained.session;
  proof.generation = retained.generation;
  std::memcpy(proof.nonce.data(), retained.nonce, 16);
  proof.known = dustNonceKnown(proof.nonce);
  return proof;
}
void DustCapture::unavailable(storage::JournalResult error) {
  proof_.known = false;
  state_ = error == storage::JournalResult::Capacity           ? TimeCardState::Oversize
           : error == storage::JournalResult::RecoveryRequired ? TimeCardState::Unsupported
                                                               : TimeCardState::Unavailable;
  LOG_ERR("BSDU", "Acquisition metadata unavailable: %u", unsigned(error));
}
bool DustCapture::startSession() {
  proof_.known = false;
  proof_.session = 0;
  pick_ = 0;
  day_ = 0;
  dayKnown_ = false;
  unopenedCount_ = 0;
  if (!entropy_ || !entropy_(context_, proof_.nonce.data(), proof_.nonce.size()) || !dustNonceKnown(proof_.nonce)) {
    state_ = TimeCardState::Unavailable;
    LOG_ERR("BSDU", "Acquisition session entropy unavailable");
    return false;
  }
  std::memcpy(scratch_.data(), "BDE1", 4);
  std::memcpy(scratch_.data() + 4, proof_.nonce.data(), 16);
  auto& entry = decodedEntry_;
  entry = {0, Adapter, Owner, Epoch, {scratch_.data(), 20}, {}};
  const auto created = journal_.enqueue(entry, proof_.session);
  if (created != storage::JournalResult::Ok) {
    unavailable(created);
    return false;
  }
  proof_.generation = 1;
  return finishChange();
}
bool DustCapture::checkpointEpoch(bool complete) {
  char bytes[26];
  std::memcpy(bytes, "BDP1", 4);
  dustPut(bytes + 4, proof_.generation, 8);
  bytes[12] = complete ? 1 : 0;
  bytes[13] = dayKnown_ ? 1 : 0;
  dustPut(bytes + 14, static_cast<uint64_t>(day_), 8);
  dustPut(bytes + 22, pick_, 4);
  return journal_.checkpoint(proof_.session, {bytes, sizeof(bytes)}) == storage::JournalResult::Ok;
}
bool DustCapture::startChange() {
  proof_.known = false;
  state_ = TimeCardState::Unavailable;
  if (proof_.generation == UINT64_MAX) {
    state_ = TimeCardState::Oversize;
    return false;
  }
  ++proof_.generation;
  if (checkpointEpoch(false)) return true;
  LOG_ERR("BSDU", "Acquisition mutation could not be marked uncertain");
  return false;
}
bool DustCapture::finishChange() {
  proof_.known = checkpointEpoch(true);
  state_ = proof_.known ? TimeCardState::Ready : TimeCardState::Unavailable;
  if (!proof_.known) LOG_ERR("BSDU", "Acquisition mutation could not be confirmed");
  return proof_.known;
}
bool DustCapture::acquired(const DownloadSpec& spec) {
  const auto terminated = [](const auto& value) {
    return value[0] && std::find(value.begin(), value.end(), '\0') != value.end();
  };
  if (!storage::valid(spec.identity) || !spec.sizeKnown || !spec.bytes || spec.bytes > 512ull * 1024 * 1024 ||
      !terminated(spec.path) || !terminated(spec.server) || !terminated(spec.account) || spec.path[0] != '/') {
    LOG_ERR("BSDU", "Unproven local acquisition rejected");
    return false;
  }
  if (!proof_.known) {
    const auto recovered = journal_.recover();
    if (recovered != storage::JournalResult::Ok) {
      unavailable(recovered);
      return false;
    }
    if (!startSession()) return false;
  }
  if (!startChange()) return false;
  const size_t server = std::strlen(spec.server.data()), account = std::strlen(spec.account.data()),
               path = std::strlen(spec.path.data());
  const size_t length = 106 + server + account + path;
  if (length > scratch_.size()) return false;
  auto* bytes = scratch_.data();
  std::memcpy(bytes, "BDF1", 4);
  dustPut(bytes + 4, proof_.session, 8);
  std::memcpy(bytes + 12, proof_.nonce.data(), 16);
  std::memcpy(bytes + 28, spec.identity.book.bytes.data(), 16);
  std::memcpy(bytes + 44, spec.identity.edition.bytes.data(), 16);
  std::memcpy(bytes + 60, spec.identity.revision.bytes.data(), 32);
  dustPut(bytes + 92, spec.bytes, 8);
  dustPut(bytes + 100, server, 2);
  dustPut(bytes + 102, account, 2);
  dustPut(bytes + 104, path, 2);
  std::memcpy(bytes + 106, spec.server.data(), server);
  std::memcpy(bytes + 106 + server, spec.account.data(), account);
  std::memcpy(bytes + 106 + server + account, spec.path.data(), path);
  uint64_t id = 0;
  auto& entry = decodedEntry_;
  entry = {0, Adapter, Owner, Claim, {bytes, length}, {}};
  const auto saved = journal_.enqueue(entry, id);
  if (saved != storage::JournalResult::Ok) {
    unavailable(saved);
    return false;
  }
  if (unopenedCount_ == unopened_.size()) {
    breakContinuity();
    return false;
  }
  unopened_[unopenedCount_++] = {id, dustPathHash(spec.path.data())};
  return finishChange();
}
bool DustCapture::decodeClaim(std::string_view bytes, DustClaim& out) {
  out = {};
  if (bytes.size() < 106 || bytes.substr(0, 4) != "BDF1") return false;
  const auto server = dustGet(bytes.data() + 100, 2), account = dustGet(bytes.data() + 102, 2),
             path = dustGet(bytes.data() + 104, 2);
  if (!server || server > 63 || !account || account > 63 || !path || path > 239 ||
      bytes.size() != 106 + server + account + path)
    return false;
  out.session = dustGet(bytes.data() + 4, 8);
  std::memcpy(out.nonce.data(), bytes.data() + 12, 16);
  std::memcpy(out.source.book.bytes.data(), bytes.data() + 28, 16);
  std::memcpy(out.source.edition.bytes.data(), bytes.data() + 44, 16);
  std::memcpy(out.source.revision.bytes.data(), bytes.data() + 60, 32);
  out.bytes = dustGet(bytes.data() + 92, 8);
  out.scope = {bytes.substr(106, server), bytes.substr(106 + server, account)};
  out.path = bytes.substr(106 + server + account, path);
  return out.session && dustNonceKnown(out.nonce) && storage::valid(out.source) && out.bytes &&
         out.bytes <= 512ull * 1024 * 1024 && out.path.front() == '/' && out.path.find('\0') == out.path.npos &&
         out.scope.server.find('\0') == out.scope.server.npos && out.scope.account.find('\0') == out.scope.account.npos;
}
bool DustCapture::validEpoch(const storage::JournalEntry& entry, DustProof proof) {
  if (!proof.known || !proof.session || !proof.generation || !dustNonceKnown(proof.nonce)) return false;
  const auto cp = entry.checkpoint;
  return entry.id == proof.session && entry.adapter == Adapter && entry.owner == Owner && entry.document == Epoch &&
         entry.payload.size() == 20 && entry.payload.substr(0, 4) == "BDE1" &&
         !std::memcmp(entry.payload.data() + 4, proof.nonce.data(), 16) && cp.size() == 26 &&
         cp.substr(0, 4) == "BDP1" && dustGet(cp.data() + 4, 8) == proof.generation && cp[12] == 1 &&
         static_cast<uint8_t>(cp[13]) <= 1 && dustGet(cp.data() + 22, 4) <= 63;
}
bool DustCapture::restore(DustProof retained) {
  breakContinuity();
  if (!retained.known || !retained.session || !dustNonceKnown(retained.nonce)) return false;
  auto& entry = decodedEntry_;
  if (journal_.read(retained.session, entry, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
      !validEpoch(entry, retained))
    return false;
  const auto cp = entry.checkpoint;
  dayKnown_ = cp[13] != 0;
  const auto bits = dustGet(cp.data() + 14, 8);
  std::memcpy(&day_, &bits, 8);
  pick_ = static_cast<uint32_t>(dustGet(cp.data() + 22, 4));
  if ((!dayKnown_ && day_) || day_ < -3700000 || day_ > 3700000) return false;
  unopenedCount_ = 0;
  uint64_t after = 0;
  while (true) {
    uint64_t id = 0;
    const auto step = journal_.next(Adapter, Owner, after, id);
    if (step == storage::JournalResult::NotFound) break;
    if (step != storage::JournalResult::Ok) return false;
    after = id;
    auto& saved = decodedEntry_;
    auto& claim = decodedClaim_;
    if (journal_.read(id, saved, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok) return false;
    if (saved.document != Claim) continue;
    if (!decodeClaim(saved.payload, claim)) return false;
    if (claim.session != retained.session || claim.nonce != retained.nonce || saved.checkpoint == "BDO1") continue;
    if (!saved.checkpoint.empty() || unopenedCount_ == unopened_.size()) return false;
    unopened_[unopenedCount_++] = {id, dustPathHash(claim.path)};
  }
  proof_ = retained;
  state_ = TimeCardState::Ready;
  return true;
}
bool DustCapture::opened(std::string_view path) {
  if (!proof_.known) return false;
  bool changing = false;
  const auto hash = dustPathHash(path);
  for (unsigned n = 0; n < unopenedCount_;) {
    const auto ref = unopened_[n];
    if (ref.hash != hash) {
      ++n;
      continue;
    }
    auto& saved = decodedEntry_;
    auto& claim = decodedClaim_;
    if (journal_.read(ref.id, saved, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
        !decodeClaim(saved.payload, claim) || claim.session != proof_.session || claim.nonce != proof_.nonce) {
      breakContinuity();
      LOG_ERR("BSDU", "Acquisition opening metadata changed");
      return false;
    }
    if (claim.path != path) {
      ++n;
      continue;
    }  // Hash is only an accelerator.
    if (!saved.checkpoint.empty()) {
      breakContinuity();
      LOG_ERR("BSDU", "Acquisition opening checkpoint changed");
      return false;
    }
    if (!changing) {
      if (!startChange()) return false;
      changing = true;
    }
    if (journal_.checkpoint(ref.id, "BDO1") != storage::JournalResult::Ok) {
      breakContinuity();
      LOG_ERR("BSDU", "Acquisition opening could not persist");
      return false;
    }
    unopened_[n] = unopened_[--unopenedCount_];
  }
  return changing ? finishChange() : true;
}

bool DustCapture::select(DustProof expected, int64_t localDay, bool dayKnown, uint32_t pick) {
  if (!proof_.known || expected != proof_ || pick > 63 || (!dayKnown && localDay) || localDay < -3700000 ||
      localDay > 3700000)
    return false;
  if (!startChange()) return false;
  day_ = localDay;
  dayKnown_ = dayKnown;
  pick_ = pick;
  return finishChange();
}
}  // namespace booksync
