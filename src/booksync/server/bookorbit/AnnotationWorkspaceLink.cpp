// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "AnnotationWorkspaceSD.h"

// Physical-image budget root only. The live runtime supplies source/account
// admission and the native provider after worker integration; this is never
// called by startup, paint, or a second task.
extern "C" bool booksync_annotation_workspace_link(booksync::Account& account, booksync::storage::ScopeView scope,
                                                   booksync::storage::SourceFile& file,
                                                   booksync::server::AnnotationNative& native, const char* root,
                                                   char* recordScratch, char* intentScratch, size_t capacity,
                                                   const booksync::storage::JournalEntry& entry,
                                                   const booksync::server::MatchCheckpoint& match,
                                                   const booksync::server::AnnotationReply& reply) {
  using namespace booksync::server;
  // Optional phase metadata is too large for the 6 KiB worker stack. It is
  // allocated once by the owner and released before foreground reading.
  auto owned = makeUniqueNoThrow<AnnotationWorkspaceSD>(account, scope, file, native, root, recordScratch,
                                                        intentScratch, capacity);
  if (!owned) {
    LOG_ERR("BSA", "Cannot allocate annotation workspace");
    return false;
  }
  auto& workspace = *owned;
  AnnotationCapture capture;
  AnnotationProgress progress;
  AnnotationPending pending;
  AnnotationBatch batch;
  AnnotationApplied applied;
  return workspace.begin(entry, match, capture) && workspace.load(AnnotationKind::Bookmark, progress, pending) &&
         workspace.batch(AnnotationKind::Bookmark, progress.cursor, batch) &&
         workspace.stage(AnnotationKind::Bookmark, reply, progress) &&
         workspace.apply(AnnotationKind::Bookmark, pending, applied) &&
         workspace.finish(AnnotationKind::Bookmark, progress) && workspace.markKnown();
}
