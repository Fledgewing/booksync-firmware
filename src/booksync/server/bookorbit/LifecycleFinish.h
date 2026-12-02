// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "PhaseHttp.h"
namespace booksync::server {
class FinishNative {
 public:
  virtual ~FinishNative() = default;
  // Exact account/source/position capture, closed-file proof and local intent
  // token must still be current. Never infer identity from the native path.
  virtual bool resolve(std::string_view bytes, MatchCheckpoint& out) { return LifecycleMatch::decode(bytes, out); }
  virtual bool admits(const storage::JournalEntry&, const MatchCheckpoint&) = 0;
  // Idempotent durable closed-file writeback; preserve newer native choices.
  virtual bool apply(const storage::JournalEntry&, const FinishIntent&, const MatchCheckpoint&) = 0;
};
// F20 operation adapter. Known complete results are checkpointed before phase
// acknowledgement. Without such a receipt an uncertain mutation is retained;
// equal current server values are never substituted for original commit proof.
class LifecycleFinish final {
 public:
  static constexpr size_t HeaderBytes = 16;
  LifecycleFinish(Account& account, storage::ScopeView scope, FinishNative& native, PhaseHttp& http, char* output,
                  size_t capacity)
      : account_(account),
        scope_(scope),
        native_(native),
        http_(http),
        output_(output),
        capacity_(capacity),
        session_(account.snapshot()) {}
  PhaseOutcome run(const SyncWriterToken&, const FinishRequest&);
  static bool decode(std::string_view, std::string_view& matched, uint64_t& entry, storage::LifecyclePhase&);

 private:
  Account& account_;
  storage::ScopeView scope_;
  FinishNative& native_;
  PhaseHttp& http_;
  char* output_;
  size_t capacity_;
  const AccountSnapshot session_;
  bool current() const;
  PhaseOutcome checkpoint(const FinishRequest&, std::string_view matched);
};
}  // namespace booksync::server
