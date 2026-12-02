// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <memory>
#include <string_view>

#include "IdentityClaim.h"
#include "booksync/storage/Identity.h"
#include "booksync/storage/LifecycleJournal.h"
#include "booksync/storage/LocalReading.h"

namespace booksync::reader {
// Serialized native producer notification; no UI callback or presentation.
inline void (*captureChanged)() = nullptr;
// Optional local metadata observes the full path before native capture.
inline void (*nativeOpeningObserved)(std::string_view) = nullptr;
// These are observations, not a second reading timer. Native totals and the
// current native session remain separate so providers cannot add them twice.
struct Sample {
  uint32_t spine = 0, page = 0, pages = 0, sourceOffset = 0;
  uint32_t totalSeconds = 0, sessionSeconds = 0, forwardTurns = 0;
  // Exact native progress slots when present; their sequences/CRC and unknown
  // bytes are distinct from the live page/source observation above.
  std::array<uint8_t, 40> rawProgress{};
  uint8_t primaryBytes = 0, backupBytes = 0;
  uint16_t nativeSessions = 0;
  uint32_t openingTotalSeconds = 0;
  std::array<uint8_t, 16> openingCounter{};
  bool hasSourceOffset = false, hasStats = false;
  std::array<uint8_t, 16> counter{};
  // Frozen F09 half-open page interval and observation time. Only the bound
  // version records these; zero time remains unknown and cannot be uploaded.
  uint32_t pageBegin = 0, pageEnd = 0;
  uint64_t observedAt = 0, nativeOpen = 0;
  bool operator==(const Sample&) const = default;
};
struct SessionObservation {
  std::array<char, 32> id{}, document{};
  uint64_t startedAt = 0, endedAt = 0;
  uint32_t seconds = 0;
  int16_t utcOffsetMinutes = 0;
  bool operator==(const SessionObservation&) const = default;
};
// Immutable evidence prepared on a worker before the native open. IDs must be
// independently issued; revision is the verified complete source SHA-256. Proof
// is adapter-private opaque bytes, never interpreted by the reader.
struct CaptureBinding {
  storage::SourceIdentity source;
  storage::ScopeView scope;
  std::string_view proof;
};
struct OpenCapture {
  std::string_view path;
  uint16_t format = 0;
  bool bound = false, inspection = false;
  CaptureBinding binding{};
};
// Main-task only, under the reader's RenderLock. Never called by paint. This
// local producer has no delivery/ack API and never changes native stores.
class Capture {
 public:
  explicit Capture(storage::LifecycleJournal& journal, uint64_t resume = 0) : journal_(journal), id_(resume) {}
  storage::JournalResult open(std::string_view path, uint16_t nativeFormat);
  storage::JournalResult open(std::string_view path, uint16_t nativeFormat, const CaptureBinding& binding);
  // Worker-only closed-file inspection. Atomically queues scoped evidence;
  // it is never a reading visit and cannot contain page/time observations.
  storage::JournalResult inspect(std::string_view path, uint16_t, const CaptureBinding&, Sample);
  static bool decodeOpen(std::string_view payload, OpenCapture& opened);
  // Preserve the native capture admission boundary across whole-graph builds.
  __attribute__((noinline)) storage::JournalResult update(Sample sample, bool closed);
  storage::JournalResult session(const SessionObservation& observation);
  storage::JournalResult artifact(std::string_view kind, std::string_view book, const char* path, bool deleted = false);
  storage::JournalResult identity(IdentityKind, const std::array<uint8_t, 16>& independentlyIssuedId);
  const Sample& lastSample() const { return previous_; }
  bool unchanged(Sample sample, bool closed) const {
    if (bound_) sample.nativeOpen = id_;
    return sampled_ && previous_ == sample && closed_ == closed;
  }
  uint64_t id() const { return id_; }
  bool hasBoundSource() const { return bound_; }
  static bool decode(std::string_view checkpoint, Sample& sample, bool& closed);

 private:
  storage::JournalResult publishOpen(std::string_view, uint16_t, const CaptureBinding&, const Sample* inspection);
  static void encodeSample(const Sample&, bool closed, bool bound, char* bytes);
  std::unique_ptr<storage::LocalReading> reading_;
  storage::LifecycleJournal& journal_;
  uint64_t id_ = 0;
  Sample previous_{};
  bool sampled_ = false, closed_ = false, bound_ = false;
  SessionObservation session_{};
  uint64_t sessionId_ = 0;
  // Bounded source/account metadata survives the open caller. Never borrowed
  // from worker/parser storage and never inferred from native row coordinates.
  storage::SourceIdentity boundSource_{};
  std::array<char, 129> boundServer_{}, boundAccount_{};
};
}  // namespace booksync::reader
