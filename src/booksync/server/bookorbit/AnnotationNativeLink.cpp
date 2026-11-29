// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "AnnotationNativeSD.h"
// One physical budget root retains the concrete provider, producer archive and
// complete SD workspace. It replaces earlier primitive-only roots, including
// the old allocating clipping projector. No startup/paint caller exists.
extern "C" bool booksync_native_annotation_provider_link(
    booksync::Account& account, booksync::server::NativeAnnotationBinding binding,
    booksync::storage::SourceFile& source, const char* root, char* record, char* native, size_t capacity,
    booksync::server::AnnotationNativeSD::Admission admission, booksync::server::AnnotationNativeSD::Issuer issuer,
    booksync::server::AnnotationNativeSD::Barrier barrier, void* context, const booksync::storage::JournalEntry& entry,
    const booksync::server::MatchCheckpoint& match, std::string_view producerClaim,
    booksync::server::AnnotationCapture& capture) {
  auto locator = makeUniqueNoThrow<booksync::server::EpubAnnotationLocator>();
  if (!locator) {
    LOG_ERR("BNA", "Cannot allocate native locator");
    return false;
  }
  auto provider = makeUniqueNoThrow<booksync::server::AnnotationNativeSD>(
      binding, source, *locator, root, record, native, capacity, admission, issuer, barrier, context);
  if (!provider) {
    LOG_ERR("BNA", "Cannot allocate native annotation phase");
    return false;
  }
  // These metadata owners exceed the worker stack budget. Their fallible
  // allocations reuse the caller's two record buffers; no payload is allocated.
  auto workspace = makeUniqueNoThrow<booksync::server::AnnotationWorkspaceSD>(account, binding.scope, source, *provider,
                                                                              root, record, native, capacity);
  if (!workspace) {
    LOG_ERR("BNA", "Cannot allocate annotation workspace");
    return false;
  }
  return provider->archive(producerClaim) && workspace->begin(entry, match, capture);
}
