// SPDX-License-Identifier: GPL-3.0-or-later
#include "DustWorker.h"

#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "Clock.h"
#include "booksync/reader/Capture.h"
namespace booksync {
namespace {
bool dustDay(ClockStatus clock, int64_t& day) {
  const auto value = projectClock(clock.evidence, clock.utcSeconds, clock.local);
  if (!value.hasDateTime() || value.utcOffsetSeconds != clock.utcOffsetSeconds) return false;
  const int64_t local = clock.utcSeconds + clock.utcOffsetSeconds;
  day = local / 86400 - (local % 86400 < 0);
  return true;
}
int64_t civilDay(int year, unsigned month, unsigned day) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned y = year - era * 400;
  const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  return int64_t(era) * 146097 + y * 365 + y / 4 - y / 100 + doy - 719468;
}
}  // namespace
uint64_t DustWorker::pathHash(std::string_view path) {
  uint64_t h = 14695981039346656037ull;
  for (unsigned char b : path) {
    h ^= b;
    h *= 1099511628211ull;
  }
  return h;
}
bool DustWorker::fileAge(uint32_t packed, ClockStatus clock, uint32_t& days) {
  days = 0;
  int64_t today = 0;
  if (!packed || !dustDay(clock, today)) return false;
  const unsigned date = packed >> 16, year = 1980 + (date >> 9), month = (date >> 5) & 15, day = date & 31;
  if (!month || month > 12 || !day) return false;
  static constexpr uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  if (day > lengths[month - 1] + (month == 2 && leap)) return false;
  const auto modified = civilDay(year, month, day);
  if (modified > today) return false;
  days = static_cast<uint32_t>(today - modified);
  return true;
}
bool DustWorker::fail(TimeCardState state) {
  result_.clear();
  result_.status.state = state;
  stage_ = Stage::Done;
  nextPending_ = false;
  verifier_.reset();
  if (state == TimeCardState::Unavailable || state == TimeCardState::Unsupported || state == TimeCardState::Oversize)
    LOG_ERR("BSDU", "Local eligibility source unavailable: %u", unsigned(state));
  return true;
}
void DustWorker::retire() {
  capture_ = nullptr;
  proof_ = {};
  fail(TimeCardState::NotSaved);
}
bool DustWorker::unchanged() const {
  return capture_ && capture_->proof() == proof_ && index_.ready() && index_.provenance() == provenance_;
}
bool DustWorker::entry(uint64_t id, storage::JournalEntry& out) {
  return history_.read(id, out, scratch_.data(), scratch_.size()) == storage::JournalResult::Ok;
}
void DustWorker::begin(DustCapture* capture, ClockStatus clock) {
  retire();
  capture_ = capture;
  clock_ = clock;
  provenance_ = index_.provenance();
  proof_ = capture ? capture->proof() : DustProof{};
  day_ = 0;
  dayKnown_ = dustDay(clock, day_);
  selectedPick_ = 0;
  claimsCount_ = observedClaims_ = poolCount_ = openingsCount_ = openingPosition_ = 0;
  rowOrdinal_ = collisions_ = 0;
  after_ = totalBytes_ = claimBytes_ = claimId_ = 0;
  unproven_ = false;
  if (!index_.ready()) return;
  if (!index_.count()) {
    fail(TimeCardState::Empty);
    return;
  }
  if (!proof_.known) {
    if (capture) fail(capture->sourceState());
    return;
  }
  if (index_.count() > storage::Index::MaxBooks) {
    fail(TimeCardState::Oversize);
    return;
  }
  const auto recovered = history_.recover();
  if (recovered != storage::JournalResult::Ok) {
    fail(recovered == storage::JournalResult::RecoveryRequired ? TimeCardState::Unsupported
                                                               : TimeCardState::Unavailable);
    return;
  }
  auto& epoch = decodedEntry_;
  if (!entry(proof_.session, epoch) || !DustCapture::validEpoch(epoch, proof_)) {
    fail(TimeCardState::Unavailable);
    return;
  }
  if (capture->dayKnown() == dayKnown_ && (!dayKnown_ || capture->day() == day_)) selectedPick_ = capture->pick();
  stage_ = Stage::Journal;
}
bool DustWorker::finishPool() {
  if (!poolCount_) return fail(unproven_ ? TimeCardState::NotSaved : TimeCardState::Empty);
  stage_ = Stage::Rank;
  if (!selector_.begin(PersonalKind::Discover, dayKnown_ ? day_ : 0, selectedPick_, {}))
    return fail(TimeCardState::Unavailable);
  return false;
}
void DustWorker::copyDustPublication(ClockStatus current, DustWidget& out) const {
  out = result_;
  int64_t day = 0;
  if (!dayKnown_ || !dustDay(current, day) || day != day_) out.fileAgeKnown = false;
}
bool DustWorker::queueNext(uint64_t token) {
  if (stage_ != Stage::Done || nextPending_ || result_.status.state != TimeCardState::Ready || !token ||
      token != result_.nextToken || !unchanged())
    return false;
  nextPending_ = true;
  return true;
}
bool DustWorker::tick(ClockStatus clock) {
  if (!unchanged()) {
    if (result_.status.state == TimeCardState::Ready || busy()) return fail(TimeCardState::NotSaved);
    return false;
  }
  int64_t day = 0;
  const bool known = dustDay(clock, day);
  if (known != dayKnown_ || (known && day != day_)) {
    begin(capture_, clock);
    return true;
  }
  if (nextPending_) {
    nextPending_ = false;
    if (!capture_->select(proof_, day_, dayKnown_, poolCount_ ? (selectedPick_ + 1) % poolCount_ : 0))
      return fail(TimeCardState::Unavailable);
    begin(capture_, clock);
    return true;
  }
  if (stage_ == Stage::Done) return false;
  if (stage_ == Stage::Journal) return tickJournal();
  if (stage_ == Stage::NativeJournal) return tickNativeJournal();
  if (stage_ == Stage::Index) return tickIndex();
  if (stage_ == Stage::OpenCheck) return tickOpenCheck();
  if (stage_ == Stage::Verify) return tickVerify();
  if (stage_ == Stage::Rank) return tickRank(clock);
  return false;
}
__attribute__((noinline)) bool DustWorker::tickJournal() {
  uint64_t id = 0;
  const auto step = history_.next("native", "local-unbound", after_, id);
  if (step == storage::JournalResult::NotFound) {
    if (!claimsCount_) return fail(observedClaims_ ? TimeCardState::Empty : TimeCardState::NotSaved);
    const auto recovered = nativeHistory_.recover();
    if (recovered != storage::JournalResult::Ok)
      return fail(recovered == storage::JournalResult::RecoveryRequired ? TimeCardState::Unsupported
                                                                        : TimeCardState::Unavailable);
    after_ = 0;
    stage_ = Stage::NativeJournal;
    return false;
  }
  if (step != storage::JournalResult::Ok) return fail(TimeCardState::Unavailable);
  after_ = id;
  auto& saved = decodedEntry_;
  if (!entry(id, saved)) return fail(TimeCardState::Unavailable);
  if (saved.document == "native-dust-file") {
    auto& claim = decodedClaim_;
    if (!DustCapture::decodeClaim(saved.payload, claim)) return fail(TimeCardState::Unsupported);
    if (claim.session == proof_.session && claim.nonce == proof_.nonce) {
      ++observedClaims_;
      if (saved.checkpoint == "BDO1") return false;
      if (!saved.checkpoint.empty()) return fail(TimeCardState::Unsupported);
      if (claimsCount_ == MaxPool) return fail(TimeCardState::Oversize);
      claims_[claimsCount_++] = {id, pathHash(claim.path)};
    }
  }

  return false;
}
__attribute__((noinline)) bool DustWorker::tickNativeJournal() {
  uint64_t id = 0;
  const auto step = nativeHistory_.next("native", "local-unbound", after_, id);
  if (step == storage::JournalResult::NotFound) {
    stage_ = Stage::Index;
    return false;
  }
  if (step != storage::JournalResult::Ok) return fail(TimeCardState::Unavailable);
  after_ = id;
  auto& saved = decodedEntry_;
  if (nativeHistory_.read(id, saved, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok)
    return fail(TimeCardState::Unavailable);
  if (saved.document == "native-source") {
    if (!reader::Capture::decodeOpen(saved.payload, decodedOpening_)) return fail(TimeCardState::Unsupported);
    if (openingsCount_ == MaxPool) return fail(TimeCardState::Oversize);
    openings_[openingsCount_++] = {id, pathHash(decodedOpening_.path)};
  }
  return false;
}
__attribute__((noinline)) bool DustWorker::tickIndex() {
  if (!claimsCount_) return fail(observedClaims_ ? TimeCardState::Empty : TimeCardState::NotSaved);
  if (rowOrdinal_ == index_.count()) return finishPool();
  const uint32_t ordinal = rowOrdinal_++;
  if (!index_.read({provenance_, ordinal}, row_)) return fail(TimeCardState::Unavailable);
  const auto hash = pathHash(row_.path.data());
  for (unsigned i = 0; i < poolCount_; ++i) {
    if (pool_[i].hash != hash) continue;
    if (++collisions_ > 1024) return fail(TimeCardState::Oversize);
    auto& saved = decodedEntry_;
    auto& previous = decodedClaim_;
    if (!entry(pool_[i].claim, saved) || !DustCapture::decodeClaim(saved.payload, previous))
      return fail(TimeCardState::Unavailable);
    if (previous.path == row_.path.data()) return false;
  }
  for (unsigned n = claimsCount_; n; --n) {
    if (claims_[n - 1].hash != hash) continue;
    if (++collisions_ > 1024) return fail(TimeCardState::Oversize);
    auto& saved = decodedEntry_;
    auto& claim = decodedClaim_;
    if (!entry(claims_[n - 1].id, saved) || !DustCapture::decodeClaim(saved.payload, claim))
      return fail(TimeCardState::Unavailable);
    if (claim.path != row_.path.data()) continue;
    if (storage::valid(row_.source) && row_.source != claim.source) {
      unproven_ = true;
      continue;
    }
    // Full scope/source/path were independently retained at first acquisition.
    // The source checker copies that binding before the shared decode buffer moves.
    if (!prepareVerifier(claim)) return fail(TimeCardState::Unavailable);
    claimBytes_ = claim.bytes;
    claimId_ = claims_[n - 1].id;
    openingPosition_ = 0;
    stage_ = Stage::OpenCheck;
    return false;
  }
  return false;
}
__attribute__((noinline)) bool DustWorker::prepareVerifier(const DustClaim& claim) {
  verifier_ = makeUniqueNoThrow<storage::SourceFile>(
      storage::BindingView{claim.scope, {}, claim.path, claim.source},
      [](void* context) { return static_cast<DustWorker*>(context)->unchanged(); }, this);
  if (verifier_ && verifier_->begin(claim.source, claim.path)) return true;
  LOG_ERR("BSDU", "Cannot prepare eligible source verification");
  return false;
}
__attribute__((noinline)) bool DustWorker::tickOpenCheck() {
  if (openingPosition_ == openingsCount_) {
    stage_ = Stage::Verify;
    return false;
  }
  const auto ref = openings_[openingPosition_++];
  if (ref.hash != pathHash(row_.path.data())) return false;
  if (++collisions_ > 1024) return fail(TimeCardState::Oversize);
  auto& saved = decodedEntry_;
  if (nativeHistory_.read(ref.id, saved, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok ||
      !reader::Capture::decodeOpen(saved.payload, decodedOpening_))
    return fail(TimeCardState::Unavailable);
  if (decodedOpening_.path == row_.path.data()) {
    verifier_.reset();
    stage_ = Stage::Index;
  }
  return false;
}
__attribute__((noinline)) bool DustWorker::tickVerify() {
  storage::SourceFile::Step step = storage::SourceFile::Step::Working;
  // At most 4 KiB per main-loop turn; every 256-byte read closes its handle.
  for (unsigned work = 0; work < 16 && step == storage::SourceFile::Step::Working; ++work) step = verifier_->step();
  if (step == storage::SourceFile::Step::Working) return false;
  verifier_.reset();
  if (step == storage::SourceFile::Step::Mismatch) {
    unproven_ = true;
    stage_ = Stage::Index;
    return false;
  }
  if (step != storage::SourceFile::Step::Verified) return fail(TimeCardState::Unavailable);
  FsFile file = Storage.open(row_.path.data(), O_RDONLY);
  if (!file) return fail(TimeCardState::Unavailable);
#if SIZE_MAX < UINT64_MAX
  const auto bytes = file.fileSize64();
#else
  const auto bytes = file.fileSize();
#endif
  const auto modified = file.modificationTime();
  const bool closed = file.close();
  if (!closed || bytes != claimBytes_) return fail(TimeCardState::Unavailable);
  if (poolCount_ == MaxPool || totalBytes_ > UINT64_MAX - bytes) return fail(TimeCardState::Oversize);
  pool_[poolCount_++] = {bytes, pathHash(row_.path.data()), claimId_, rowOrdinal_ - 1, modified};
  totalBytes_ += bytes;
  stage_ = Stage::Index;
  return false;
}
__attribute__((noinline)) bool DustWorker::tickRank(ClockStatus clock) {
  if (selector_.busy()) selector_.tick(1);
  if (selector_.busy()) return false;
  const auto& picked = selector_.result();
  if (picked.state != PersonalState::Ready) return fail(TimeCardState::Unavailable);
  result_.clear();
  result_.book = picked.record.book;
  result_.files = poolCount_;
  result_.totalBytes = totalBytes_;
  for (unsigned i = 0; i < poolCount_; ++i)
    if (pool_[i].ordinal == picked.record.book.key.ordinal)
      result_.fileAgeKnown = fileAge(pool_[i].modified, clock, result_.fileAgeDays);
  if (nextToken_ == UINT64_MAX) return fail(TimeCardState::Oversize);
  result_.nextToken = ++nextToken_;
  result_.status.state = TimeCardState::Ready;
  stage_ = Stage::Done;
  return true;
}
PersonalState DustWorker::availability(PersonalKind kind) const {
  return kind == PersonalKind::Discover && stage_ == Stage::Rank ? PersonalState::Ready : PersonalState::NotSaved;
}
PersonalStep DustWorker::read(PersonalKind kind, uint32_t ordinal, PersonalRecord& out) {
  out = {};
  if (kind != PersonalKind::Discover || !unchanged()) return PersonalStep::Error;
  if (ordinal >= poolCount_) return PersonalStep::End;
  const BookKey key{provenance_, pool_[ordinal].ordinal};
  if (!index_.read(key, row_) || !index_.summary(key, out.book)) return PersonalStep::Error;
  std::memcpy(out.identity.data(), row_.path.data(), row_.path.size());
  return PersonalStep::Record;
}
PersonalStep DustWorker::find(PersonalKind kind, std::string_view identity, uint32_t& ordinal) {
  if (kind != PersonalKind::Discover || !unchanged()) return PersonalStep::Error;
  const auto hash = pathHash(identity);
  for (unsigned i = 0; i < poolCount_; ++i) {
    if (pool_[i].hash != hash) continue;
    if (++collisions_ > 1024) return PersonalStep::Error;
    if (!index_.read({provenance_, pool_[i].ordinal}, row_)) return PersonalStep::Error;
    if (identity == row_.path.data()) {
      ordinal = i;
      return PersonalStep::Record;
    }
  }
  return PersonalStep::End;
}
}  // namespace booksync
