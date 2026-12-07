// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <optional>

#include "AnnotationNativeSD.h"
#include "LiveBookStatus.h"
#include "LiveSync.h"
#include "NativeDelivery.h"
#include "NativeProgress.h"
#include "NativeState.h"
namespace booksync::server {
struct LiveSync::NativeFrame {
  LiveSync& owner;
  reader::OpenCapture open;
  Paths state, stateCapture, progressCapture, position;
  std::unique_ptr<storage::SourceFile> file;
  std::array<char, 65> route{};
  std::array<char, 96> root{};
  std::array<char, 112> workspaceRoot{};
  explicit NativeFrame(LiveSync& value) : owner(value) {}
  bool prepare(const storage::JournalEntry& entry) {
    if (!workerPermitted(&owner) || !reader::Capture::decodeOpen(entry.payload, open) || !open.bound ||
        open.binding.scope != owner.scope_.scopeTokens())
      return false;
    storage::Revision digest;
    const auto& source = open.binding.source;
    if (!storage::SourceFile::lookupDigest(
            {owner.scope_.server.data(),
             owner.scope_.account.data(),
             {reinterpret_cast<const char*>(source.book.bytes.data()), source.book.bytes.size()},
             {reinterpret_cast<const char*>(source.edition.bytes.data()), source.edition.bytes.size()},
             {reinterpret_cast<const char*>(source.revision.bytes.data()), source.revision.bytes.size()}},
            digest))
      return false;
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < digest.bytes.size(); ++i) {
      route[i * 2] = digits[digest.bytes[i] >> 4];
      route[i * 2 + 1] = digits[digest.bytes[i] & 15];
    }
    char suffix[48];
    std::snprintf(suffix, sizeof(suffix), open.inspection ? ".inspection-state-%llu" : ".state-%llu",
                  static_cast<unsigned long long>(entry.id));
    if (!stateCapture.set("/.booksync/native-", route.data(), suffix)) return false;
    std::snprintf(suffix, sizeof(suffix), open.inspection ? ".inspection-progress-%llu" : ".progress-%llu",
                  static_cast<unsigned long long>(entry.id));
    if (!progressCapture.set("/.booksync/native-", route.data(), suffix) ||
        !state.set("/.booksync/native-", route.data(), ".state") ||
        !position.set("/.booksync/native-", route.data(), ".position"))
      return false;
    const auto n = std::snprintf(root.data(), root.size(), "/.booksync/replica-%s", route.data());
    if (n <= 0 || size_t(n) >= root.size()) return false;
    const auto workspace = std::snprintf(workspaceRoot.data(), workspaceRoot.size(), "%s-%s", root.data(),
                                         open.inspection ? "inspection" : "native");
    if (workspace <= 0 || size_t(workspace) >= workspaceRoot.size()) return false;
    file = makeUniqueNoThrow<storage::SourceFile>(storage::BindingView{open.binding.scope, {}, open.path, source},
                                                  workerPermitted, &owner);
    return file && file->verify(source, open.path);
  }
  struct StateOwner {
    std::unique_ptr<char[]> capturedBytes{makeUniqueNoThrow<char[]>(NativeStateStore::MaxBytes)};
    std::unique_ptr<char[]> currentBytes{makeUniqueNoThrow<char[]>(NativeStateStore::MaxBytes)};
    NativeStateStore captured, current;
    NativeState evidence;
    __attribute__((noinline)) explicit StateOwner(NativeFrame& frame)
        : captured(frame.stateCapture.publicationPaths(), capturedBytes.get(), NativeStateStore::MaxBytes),
          current(frame.state.publicationPaths(), currentBytes.get(), NativeStateStore::MaxBytes),
          evidence(frame.owner.account_, frame.owner.scope_.scopeTokens(), *frame.file, captured, current) {}
    bool ready() const { return capturedBytes && currentBytes; }
  };
  struct ProgressOwner {
    std::unique_ptr<char[]> capturedBytes{makeUniqueNoThrow<char[]>(ProgressCapture::MaxBytes)};
    std::unique_ptr<char[]> currentBytes{makeUniqueNoThrow<char[]>(storage::PositionStore::MaxBytes)};
    ProgressCapture captured;
    storage::PositionStore current;
    NativeProgress evidence;
    __attribute__((noinline)) explicit ProgressOwner(NativeFrame& frame)
        : captured(frame.progressCapture.publicationPaths(), capturedBytes.get(), ProgressCapture::MaxBytes),
          current(frame.position.publicationPaths()),
          evidence(frame.owner.account_, frame.owner.scope_.scopeTokens(), *frame.file, captured, current,
                   currentBytes.get(), storage::PositionStore::MaxBytes) {}
    bool ready() const { return capturedBytes && currentBytes; }
  };
  struct AnnotationOwner {
    std::unique_ptr<char[]> record{makeUniqueNoThrow<char[]>(AnnotationRecordCodec::MaxBytes)};
    std::unique_ptr<char[]> nativeBytes{makeUniqueNoThrow<char[]>(AnnotationRecordCodec::MaxBytes)};
    EpubAnnotationLocator locator;
    AnnotationNativeSD native;
    AnnotationWorkspaceSD workspace;
    __attribute__((noinline)) AnnotationOwner(NativeFrame& frame, const storage::JournalEntry& entry)
        : native({frame.owner.scope_.scopeTokens(), frame.open.binding.source, frame.open.path, {}, {}, entry.document},
                 *frame.file, locator, frame.root.data(), record.get(), nativeBytes.get(),
                 AnnotationRecordCodec::MaxBytes, workerPermitted, issue, barrier, &frame.owner),
          workspace(frame.owner.account_, frame.owner.scope_.scopeTokens(), *frame.file, native,
                    frame.workspaceRoot.data(), record.get(), nativeBytes.get(), AnnotationRecordCodec::MaxBytes) {}
    static bool barrier(void* context, const char* path) {
      return workerPermitted(context) && storage::FilePublish::syncParent(path) && workerPermitted(context);
    }
    bool ready() const { return record && nativeBytes; }
  };
};
bool LiveSync::freeze(const storage::JournalEntry& entry) {
  CopyWorkspace<NativeFrame> frame;
  frame.init(*this);
  if (!frame || !frame->prepare(entry)) return false;
  {
    CopyWorkspace<NativeFrame::StateOwner> state;
    state.init(*frame);
    if (!state || !state->ready() || !state->evidence.freeze(entry)) {
      LOG_ERR("BSS", "Native state capture deferred");
      return false;
    }
  }
  CopyWorkspace<NativeFrame::ProgressOwner> progress;
  progress.init(*frame);
  // Inspection never manufactures an outgoing position. F19 owns explicit
  // delivery/override intents; the real GET result is retained in PositionStore.
  if (!progress || !progress->ready() || !progress->evidence.freeze(entry, {}, false)) {
    LOG_ERR("BSS", "Native position capture deferred");
    return false;
  }
  return true;
}
PhaseOutcome LiveSync::finish(const SyncWriterToken& token, const FinishRequest& request) {
  auto* source = adapter_.bookStatusSource();
  auto arena = makeUniqueNoThrow<char[]>(PhaseHttp::ScratchBytes);
  auto wire = arena ? makeUniqueNoThrow<PhaseHttp>(http_, login_, PhaseDevice{request_.device, {}}, arena.get(),
                                                   PhaseHttp::ScratchBytes, request_.permitted)
                    : nullptr;
  if (!source || !wire || !workerPermitted(this)) {
    LOG_ERR("BSF", "Finish transport unavailable");
    return PhaseOutcome::Unavailable;
  }
  wire->beginPhase();
  return deliverBookStatus(token, request, *wire, account_, *source, scope_.scopeTokens(), output_->data(),
                           storage::LifecycleJournal::MaxCheckpoint);
}
PhaseOutcome LiveSync::phase(const SyncWriterToken& token, const PhaseRequest& request) {
  // All optional payload workspaces are worker-lifetime, fallible allocations.
  // Separate buffers preserve evidence views across transport parsing/writeback.
  auto arena = makeUniqueNoThrow<char[]>(PhaseHttp::ScratchBytes);
  auto wire = arena ? makeUniqueNoThrow<PhaseHttp>(http_, login_, PhaseDevice{request_.device, {}}, arena.get(),
                                                   PhaseHttp::ScratchBytes, request_.permitted)
                    : nullptr;
  if (!wire) {
    LOG_ERR("BSS", "Native phase transport allocation deferred");
    return request.reconcile ? PhaseOutcome::Unavailable : PhaseOutcome::NotCommitted;
  }
  memo_.workspace(arena.get(), PhaseHttp::ScratchBytes);
  wire->beginPhase();
  const auto outcome = dispatch(token, request, *wire);
  matchAbsent_ = request.phase == storage::LifecyclePhase::Match && wire->matchAbsent();
  // A complete phase can contain many annotation exchanges and ACK batches.
  // Only a fresh phase with no possible earlier mutation may retire its attempt.
  if (!request.reconcile && !wire->mutationPossible() && outcome != PhaseOutcome::Confirmed &&
      outcome != PhaseOutcome::Checkpointed)
    return PhaseOutcome::NotCommitted;
  return outcome;
}
PhaseOutcome LiveSync::dispatch(const SyncWriterToken& token, const PhaseRequest& request, PhaseHttp& wire) {
  auto outcome = PhaseOutcome::Unavailable;
  if (isBookPosition(request.entry.payload)) {
    auto* source = adapter_.bookStatusSource();
    return source ? deliverBookPosition(token, request, wire, *source, scope_.scopeTokens(), output_->data(),
                                        storage::LifecycleJournal::MaxCheckpoint)
                  : PhaseOutcome::Unavailable;
  }
  if (request.phase == storage::LifecyclePhase::Match || request.phase == storage::LifecyclePhase::Stats) {
    CopyWorkspace<NativeEvidence> evidence;
    evidence.init(account_, scope_.scopeTokens(), pages_);
    if (evidence) {
      if (request.phase == storage::LifecyclePhase::Match) {
        LifecycleMatch handler(account_, *evidence, wire, output_->data(), storage::LifecycleJournal::MaxCheckpoint);
        outcome = handler.run(token, request);
      } else {
        auto batch = makeUniqueNoThrow<StatsEvent[]>(LifecycleStats::Batch);
        if (batch) {
          LifecycleStats handler(account_, *evidence, wire, batch.get(), LifecycleStats::Batch, output_->data(),
                                 storage::LifecycleJournal::MaxCheckpoint);
          outcome = handler.run(token, request);
        }
      }
    }
  } else {
    CopyWorkspace<NativeFrame> frame;
    frame.init(*this);
    if (frame && frame->prepare(request.entry)) {
      if (request.phase == storage::LifecyclePhase::Annotations) {
        CopyWorkspace<NativeFrame::AnnotationOwner> annotations;
        annotations.init(*frame, request.entry);
        if (annotations && annotations->ready() &&
            delivery_->claims(frame->open.binding.source, &annotations->native,
                              [](void* native, std::string_view claim) {
                                return static_cast<AnnotationNativeSD*>(native)->archive(claim);
                              })) {
          LifecycleAnnotations handler(account_, annotations->workspace, wire);
          outcome = handler.run(token, request);
        }
      } else if (request.phase == storage::LifecyclePhase::State) {
        CopyWorkspace<NativeFrame::StateOwner> state;
        state.init(*frame);
        if (state && state->ready()) {
          MemoState transport(
              wire, memo_, frame->open.binding.source,
              [](void* raw) { return static_cast<NativeState*>(raw)->observed(); }, &state->evidence);
          LifecycleState handler(account_, state->evidence, transport, output_->data(),
                                 storage::LifecycleJournal::MaxCheckpoint);
          outcome = handler.run(token, request);
          if (outcome == PhaseOutcome::Checkpointed && transport.readOnly() &&
              !memo_.save(frame->open.binding.source, false, *request.confirmedCheckpoint))
            outcome = PhaseOutcome::Unavailable;
        }
      } else if (request.phase == storage::LifecyclePhase::Progress) {
        CopyWorkspace<NativeFrame::ProgressOwner> progress;
        progress.init(*frame);
        if (progress && progress->ready()) {
          MemoProgress transport(
              wire, memo_, frame->open.binding.source,
              [](void* raw) { return static_cast<NativeProgress*>(raw)->observed(); }, &progress->evidence);
          LifecycleProgress handler(account_, progress->evidence, transport, output_->data(),
                                    storage::LifecycleJournal::MaxCheckpoint);
          outcome = handler.run(token, request);
          if (outcome == PhaseOutcome::Checkpointed && transport.readOnly() &&
              !memo_.save(frame->open.binding.source, true, *request.confirmedCheckpoint))
            outcome = PhaseOutcome::Unavailable;
        }
      }
    }
  }
  return outcome;
}
}  // namespace booksync::server
