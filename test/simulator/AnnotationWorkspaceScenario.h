// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/server/bookorbit/AnnotationWorkspaceSD.h"

// A synthetic projection port isolates workspace ordering from the later native
// mapper. Publication uses real HAL files and abrupt process exits; this is not
// a native bookmark importer or live server scenario.
inline bool annotationWorkspaceScenario(bool restart, booksync::Account& account, booksync::storage::ScopeView scope,
                                        booksync::storage::SourceFile& source,
                                        const booksync::storage::JournalEntry& entry, char* scratch, size_t capacity) {
  using namespace booksync::server;
  using namespace booksync::storage;
  class Native final : public AnnotationNative, public AnnotationProjection, public AnnotationRecordReader {
    std::array<uint8_t, 16> saved_{};
    static constexpr PublishPaths paths() {
      return {"/.booksync/native-app.workspace-projection", "/.booksync/native-app.workspace-projection.tmp",
              "/.booksync/native-app.workspace-projection.bak"};
    }
    static bool valid(FsFile& file, void*) {
      uint8_t id[16];
      return file.fileSize() == sizeof(id) && file.read(id, sizeof(id)) == int(sizeof(id)) && id[0] == 71;
    }

   public:
    bool annotationAdmitted() const override { return true; }
    bool annotationEnabled() const override { return true; }
    bool annotationLegacyEnabled() const override { return true; }
    bool annotationSnapshotCurrent(AnnotationKind, uint64_t generation) const override { return generation == 9; }
    bool snapshot(AnnotationKind, const JournalEntry&, AnnotationSnapshot& out) override {
      out.state.flags = 31;
      out.state.nativeGeneration = 9;
      out.rows = this;
      return true;
    }
    const AnnotationRecord* at(size_t) override { return nullptr; }
    bool resolve(AnnotationKind, const AnnotationChange&, std::array<uint8_t, 16>& id) override {
      id = {};
      return true;
    }
    AnnotationProjection& projection(AnnotationKind) override { return *this; }
    bool issue(std::array<uint8_t, 16>& id) override {
      id.fill(71);  // Synthetic entropy, independent of backend row identity.
      return true;
    }
    bool known(const AnnotationSpoolBinding&) override { return true; }
    bool projectionReceipt(const AnnotationRecord& intent, AnnotationRow& row) override {
      row = intent.change.row;
      row.datetime = "2026-11-28 10:00:00";
      row.fields |= Date | Start;
      return true;
    }
    bool project(const AnnotationRecord& row, uint64_t generation, bool& applied) override {
      applied = false;
      if (generation != 9 || row.change.row.serverId != 19 || row.change.row.note != "synthetic note") return false;
      FilePublish publish(paths(), valid);
      if (!Storage.exists(paths().current) && !Storage.exists(paths().backup)) {
        if (!publish.begin(row.nativeId.size()) || !publish.write(row.nativeId.data(), row.nativeId.size()) ||
            !publish.finishNew())
          return false;
      }
      if (!publish.confirm()) return false;
      auto file = Storage.open(paths().current, O_RDONLY);
      const bool read = file && file.read(saved_.data(), saved_.size()) == int(saved_.size());
      const bool closed = file.close();
      applied = read && closed && saved_ == row.nativeId;
      return applied;
    }
  };
  static Native native;
  static std::array<char, AnnotationRecordCodec::MaxBytes> intentScratch;
  static std::optional<AnnotationWorkspaceSD> workspace;
  workspace.emplace(account, scope, source, native, "/.booksync/native-workspace", scratch, intentScratch.data(),
                    capacity);
  NativeCaptureGate gate(account, scope, source);
  if (!gate.verify(entry)) return false;
  MatchCheckpoint match;
  match.source = gate.opened().binding.source;
  AnnotationCapture capture;
  if (!workspace->begin(entry, match, capture)) return false;
  AnnotationProgress progress;
  AnnotationPending pending;
  constexpr auto kind = AnnotationKind::Bookmark;
  if (!workspace->load(kind, progress, pending)) return false;
  if (progress.done) return restart && !pending.exists && progress.cursor == 0;
  if (!pending.exists) {
    if (restart) return false;
    AnnotationChange row;
    row.row.serverId = 19;
    row.row.version = 1;
    row.row.start = "/raw/future-place";
    row.row.note = "synthetic note";
    row.row.fields = Start;
    if (!workspace->stage(kind, {MatchResult::Ok, &row, 1}, {0, true}) || !workspace->load(kind, progress, pending))
      return false;
  }
  AnnotationApplied applied;
  if (!workspace->apply(kind, pending, applied) || applied.count != 1 || !applied.reader) return false;
  const auto* receipt = applied.reader->at(0);
  if (!receipt || !receipt->applied || receipt->verified || !receipt->change || receipt->change->row.serverId != 19)
    return false;
  if (receipt->change->row.datetime != "2026-11-28 10:00:00" || receipt->change->row.start != "/raw/future-place")
    return false;
  const auto* original = pending.reader ? pending.reader->at(0) : nullptr;
  if (!original || original->row.start != "/raw/future-place" || !original->row.datetime.empty()) return false;
  if (restart && !workspace->finish(kind, pending.next)) return false;
  return gate.verify(entry);
}
