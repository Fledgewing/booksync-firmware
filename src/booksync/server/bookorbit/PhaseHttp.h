// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AnnotationRecord.h"
#include "LifecycleProgress.h"
#include "LifecycleState.h"
#include "LifecycleStats.h"
#include "PhaseJson.h"
#include "PhasePayload.h"
#include "booksync/services/Finish.h"
namespace booksync::server {
struct FinishRemote {
  MatchResult result = MatchResult::Unavailable;
  FinishValues value;
};
struct PhaseDevice {
  std::string_view id;
  std::string_view time;  // Optional verified local wall time; never fabricated.
};
// Sole-worker session, borrowed login/device/arena. At most one HTTP transaction
// and one decoded row are live. Replies borrow arena until the next operation.
// Large annotation replies use a disposable BAR1 spool, validated in full before
// publication; the durable workspace still stages it before native application.
class PhaseHttp final : public MatchTransport,
                        public StatsTransport,
                        public AnnotationTransport,
                        public StateTransport,
                        public ProgressTransport,
                        public AnnotationChangeReader {
 public:
  static constexpr size_t ScratchBytes = AnnotationRecordCodec::MaxBytes;
  PhaseHttp(HttpPort& http, const HttpLogin& login, PhaseDevice device, char* scratch, size_t capacity,
            PhasePayload::Permitted permitted)
      : http_(http),
        login_(login),
        device_(device),
        arena_(scratch),
        capacity_(capacity),
        permitted_(permitted),
        payload_(permitted),
        json_(read, this, scratch, capacity) {}
  ~PhaseHttp() override;
  MatchReply check(const SyncWriterToken&, const MatchQuery&, bool reconcile) override;
  StatsReply upload(const SyncWriterToken&, const StatsQuery&, bool reconcile) override;
  AnnotationReply exchange(const SyncWriterToken&, AnnotationKind, std::string_view, const AnnotationBatch&, bool,
                           bool) override;
  MatchResult acknowledge(const SyncWriterToken&, AnnotationKind, std::string_view, const AnnotationApplied&) override;
  StateReply exchange(const SyncWriterToken&, const StateQuery&, bool reconcile) override;
  using ProgressTransport::exchange;
  const AnnotationChange* at(size_t) override;
  // Reset once for a complete owner phase, never for each HTTP exchange.
  void beginPhase() { mutationPossible_ = false; }
  bool mutationPossible() const { return mutationPossible_; }
  bool matchAbsent() const { return matchAbsent_; }
  int lastStatus() const { return status_; }
  uint32_t connectorOwner() const { return login_.owner; }
  FinishRemote finishDetail(const SyncWriterToken&, uint64_t book);
  MatchResult finishStatus(const SyncWriterToken&, uint64_t book, ReadingStatus);
  MatchResult finishRating(const SyncWriterToken&, uint64_t book, uint8_t rating);

 protected:
  ProgressReply request(const SyncWriterToken&, std::string_view method, std::string_view path, const ProgressQuery&,
                        bool) override;

 private:
  enum class ReplyKind : uint8_t { Match, Stats, State, Annotations, Ack };
  HttpPort& http_;
  const HttpLogin& login_;
  PhaseDevice device_;
  char* arena_;
  size_t capacity_;
  PhasePayload::Permitted permitted_;
  PhasePayload payload_;
  PhaseJson json_;
  FsFile rowsFile_;
  std::array<MatchRow, LifecycleMatch::MaxRows> matches_{};
  AnnotationRecord row_{};
  StatsReply stats_{};
  StateValues state_{};
  std::string_view hash_;
  uint64_t replyOffset_ = 0;
  size_t count_ = 0, next_ = 0;
  int status_ = 0;
  bool more_ = false, rejected_ = false, mutationPossible_ = false, unmatched_ = false, matchAbsent_ = false;
  void recordMutation() { mutationPossible_ |= http_.requestStarted() && status_ != 401 && status_ != 403; }
  AnnotationKind annotationKind_ = AnnotationKind::Highlight;
  std::array<char, 256> finishRoute_{};
  static constexpr const char* ReplyPath = "/.booksync/phase.reply.tmp";
  bool begin();
  bool envelope();
  bool book(std::string_view hash);
  bool finishPayload();
  MatchResult perform(std::string_view path, ReplyKind);
  bool decode(PhaseJson&, ReplyKind);
  bool results(PhaseJson&, ReplyKind);
  bool match(PhaseJson&);
  bool result(PhaseJson&, ReplyKind);
  bool changes(PhaseJson&);
  bool annotation(PhaseJson&, AnnotationOp);
  bool emit(const AnnotationRow&, AnnotationKind);
  bool receipt(const AnnotationReceipt&, AnnotationKind);
  bool finishRoute(uint64_t, std::string_view suffix, bool device);
  FinishRemote finishReply(bool status, bool rating, uint64_t expectedBook);
  static int read(void*, char*, size_t);
  static bool writeRecord(void*, std::string_view);
};
}  // namespace booksync::server
