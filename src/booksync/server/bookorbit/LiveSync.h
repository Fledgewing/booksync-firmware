// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LiveAdapter.h"
#include "NativeEvidence.h"
#include "PhaseHttp.h"
#include "SyncScopes.h"
#include "booksync/storage/SourceFile.h"
namespace booksync::server {
SyncWorkResult runLiveSync(LiveAdapter&, Account&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, SyncPublication&);
// Sole admitted worker lifetime. No clients survive its enclosing session.
class NativeDelivery;
class LiveSync final {
 public:
  LiveSync(Account&, LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, SyncPublication&);
  ~LiveSync();
  SyncWorkResult run();
  PhaseOutcome phase(const SyncWriterToken&, const PhaseRequest&);
 private:
  struct NativeFrame;
  struct Paths {
    std::array<std::array<char, 192>, 3> text{};
    bool set(const char* prefix, std::string_view key, const char* suffix);
    storage::PublishPaths view() const { return {text[0].data(), text[1].data(), text[2].data()}; }
  } scopePaths_, queuePaths_, authorityPaths_;
  Account& account_;
  LiveAdapter& adapter_;
  HttpPort& http_;
  const HttpLogin& login_;
  const SyncWorkRequest& request_;
  SyncPublication& publication_;
  SyncScope scope_{};
  std::array<char, 65> scopeKey_{}, sourceKey_{};
  std::array<char, 1064> proof_{};
  std::unique_ptr<char[]> journalScratch_, output_;
  storage::PageJournal pages_{"/.booksync/pages"};
  std::unique_ptr<storage::LifecycleJournal> journal_;
  std::unique_ptr<NativeDelivery> delivery_;
  bool select();
  bool catalog();
  bool inspect();
  bool drain();
  bool freeze(const storage::JournalEntry&);
  static bool admitted(void*);
  static bool issue(void*, std::array<uint8_t, 16>&);
};
}  // namespace booksync::server
