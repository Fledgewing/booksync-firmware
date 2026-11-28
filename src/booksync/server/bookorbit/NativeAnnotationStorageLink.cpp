// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationReplica.h"
#include "NativeAnnotationLedger.h"
#include "NativeBookmarkFile.h"
#include "NativeClippingFile.h"
#include "booksync/reader/IdentityArchive.h"

// Physical-image budget root only; no startup or paint caller. Retain these
// concrete storage operations before the sole worker supplies their admission.
extern "C" {
struct NativeAnnotationStorageLink {
  decltype(&booksync::server::AnnotationReplica::createNative) create;
  decltype(&booksync::server::AnnotationReplica::refreshNative) refresh;
  decltype(&booksync::server::AnnotationReplica::prepare) prepare;
  decltype(&booksync::server::AnnotationReplica::markApplied) applied;
  decltype(&booksync::server::AnnotationReplica::recover) recover;
  decltype(&booksync::server::AnnotationReplica::row) row;
  decltype(&booksync::server::NativeAnnotationLedger::observe) observe;
  decltype(&booksync::server::NativeAnnotationLedger::prepare) nativePrepare;
  decltype(&booksync::server::NativeAnnotationLedger::finish) finish;
  decltype(&booksync::server::NativeAnnotationLedger::markKnown) known;
  decltype(&booksync::server::NativeAnnotationLedger::recover) nativeRecover;
  decltype(&NativeBookmarkFile::read) bookmarks;
  decltype(&NativeBookmarkFile::apply) bookmarkApply;
  decltype(&NativeClippingFile::read) clippings;
  decltype(&NativeClippingFile::deletion) deletions;
  decltype(&NativeClippingFile::apply) clippingApply;
  decltype(&NativeClippingFile::retireDeletion) retire;
  decltype(&booksync::reader::IdentityArchive::load) claims;
  decltype(&booksync::reader::IdentityArchive::put) archive;
};
extern const NativeAnnotationStorageLink booksync_native_annotation_storage_link = {
    &booksync::server::AnnotationReplica::createNative,
    &booksync::server::AnnotationReplica::refreshNative,
    &booksync::server::AnnotationReplica::prepare,
    &booksync::server::AnnotationReplica::markApplied,
    &booksync::server::AnnotationReplica::recover,
    &booksync::server::AnnotationReplica::row,
    &booksync::server::NativeAnnotationLedger::observe,
    &booksync::server::NativeAnnotationLedger::prepare,
    &booksync::server::NativeAnnotationLedger::finish,
    &booksync::server::NativeAnnotationLedger::markKnown,
    &booksync::server::NativeAnnotationLedger::recover,
    &NativeBookmarkFile::read,
    &NativeBookmarkFile::apply,
    &NativeClippingFile::read,
    &NativeClippingFile::deletion,
    &NativeClippingFile::apply,
    &NativeClippingFile::retireDeletion,
    &booksync::reader::IdentityArchive::load,
    &booksync::reader::IdentityArchive::put};
}
