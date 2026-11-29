// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "AnnotationNativeSD.h"
// Physical budget root only. The sole worker supplies the closed binding and
// reuses its two record buffers; no startup, paint or foreground caller exists.
extern "C" bool booksync_native_annotation_provider_link(
    booksync::server::NativeAnnotationBinding binding, booksync::storage::SourceFile& source, const char* root,
    char* record, char* native, size_t capacity, booksync::server::AnnotationNativeSD::Admission admission,
    booksync::server::AnnotationNativeSD::Issuer issuer, booksync::server::AnnotationNativeSD::Barrier barrier,
    void* context, const booksync::storage::JournalEntry& entry, booksync::server::AnnotationSnapshot& snapshot) {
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
  return provider->snapshot(booksync::server::AnnotationKind::Highlight, entry, snapshot);
}
