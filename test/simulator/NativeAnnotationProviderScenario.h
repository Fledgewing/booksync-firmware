// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>

#include "booksync/server/bookorbit/AnnotationNativeSD.h"
inline bool nativeAnnotationProviderScenario(const char* mode, booksync::Account& account,
                                             booksync::storage::ScopeView scope, booksync::storage::SourceFile& source,
                                             const booksync::storage::JournalEntry& entry) {
  using namespace booksync;
  using namespace booksync::server;
  if (!std::string_view(mode).starts_with("provider-")) return true;
  NativeCaptureGate gate(account, scope, source);
  if (!gate.verify(entry)) return false;
  struct Lease {
    Account& account;
    AccountSnapshot pinned;
    NativeCaptureGate& gate;
    const storage::JournalEntry& entry;
  };
  Lease lease{account, account.snapshot(), gate, entry};
  const auto admit = [](void* p) {
    auto& l = *static_cast<Lease*>(p);
    const auto now = l.account.snapshot();
    return now.syncReady && now.syncOwner == l.pinned.syncOwner && now.ticket.owner == l.pinned.ticket.owner &&
           now.ticket.epoch == l.pinned.ticket.epoch;
  };
  const auto issue = [](void*, std::array<uint8_t, 16>& id) {
    id.fill(0);
    id[0] = 37;
    return true;
  };
  // POSIX directory barriers are also used by all private journal records; the
  // native publication receives the same platform-specific durable barrier.
  const auto barrier = [](void*, const char* path) { return storage::FilePublish::syncParent(path); };
  auto record = makeUniqueNoThrow<char[]>(AnnotationRecordCodec::MaxBytes);
  auto native = makeUniqueNoThrow<char[]>(AnnotationRecordCodec::MaxBytes);
  auto locator = makeUniqueNoThrow<EpubAnnotationLocator>();
  if (!record || !native || !locator) return false;
  NativeAnnotationBinding binding{scope,       gate.opened().binding.source, gate.opened().path, "Synthetic",
                                  "Synthetic", "book-1/file-1/source-token"};
  auto provider = makeUniqueNoThrow<AnnotationNativeSD>(binding, source, *locator, "/.booksync/provider", record.get(),
                                                        native.get(), AnnotationRecordCodec::MaxBytes, admit, issue,
                                                        barrier, &lease);
  if (!provider) return false;
  AnnotationRecord incoming;
  incoming.origin = AnnotationOrigin::Remote;
  incoming.nativeId[0] = 37;
  incoming.change.row.serverId = 37;
  incoming.change.row.version = 1;
  incoming.change.row.datetime = "2026-01-01 01:02:03";
  incoming.change.row.start = "/body/DocFragment[1]/body/p[1]/text().0";
  incoming.change.row.end = "/body/DocFragment[1]/body/p[1]/text().5";
  incoming.change.row.format = "xpointer";
  incoming.change.row.text = "PASS:";
  for (auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark}) {
    AnnotationSnapshot capture;
    if (!provider->snapshot(kind, entry, capture)) return false;
    bool applied = false;
    if (!provider->projection(kind).project(incoming, capture.state.nativeGeneration, applied) || !applied)
      return false;
    AnnotationRow receipt;
    if (!provider->projection(kind).projectionReceipt(incoming, receipt) || receipt.start != incoming.change.row.start)
      return false;
    if (!provider->snapshot(kind, entry, capture) || capture.state.rows || capture.state.keys != 1) return false;
    std::array<uint8_t, 16> id;
    if (!provider->resolve(kind, incoming.change, id) || id != incoming.nativeId) return false;
  }
  return gate.verify(entry);
}
