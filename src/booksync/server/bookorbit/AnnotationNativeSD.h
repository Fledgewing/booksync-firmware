// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AnnotationIndex.h"
#include "AnnotationLocator.h"
#include "AnnotationReplica.h"
#include "AnnotationWorkspaceSD.h"
#include "NativeBookmarkFile.h"
#include "NativeClippingFile.h"
#include "booksync/reader/IdentityArchive.h"
namespace booksync::server {
// Immutable worker binding. Its views outlive this phase and come from retained
// source/match evidence, never a path lookup or a current foreground reader.
struct NativeAnnotationBinding {
  storage::ScopeView scope;
  storage::SourceIdentity source;
  std::string_view path, title, author, document;
  bool enabled = true, legacyEnabled = true;
};
class AnnotationNativeSD final : public AnnotationNative {
 public:
  using Admission = bool (*)(void*);
  using Issuer = bool (*)(void*, std::array<uint8_t, 16>&);
  using Barrier = bool (*)(void*, const char*);
  AnnotationNativeSD(NativeAnnotationBinding, storage::SourceFile&, AnnotationLocator&, const char* root,
                     char* recordScratch, char* nativeScratch, size_t capacity, Admission, Issuer, Barrier, void*);
  bool annotationAdmitted() const override;
  bool annotationBoundTo(storage::ScopeView scope, const storage::SourceIdentity& source,
                         std::string_view path) const override {
    return annotationAdmitted() && scope == binding_.scope && source == binding_.source && path == binding_.path;
  }
  bool annotationEnabled() const override { return binding_.enabled; }
  bool annotationLegacyEnabled() const override { return binding_.legacyEnabled; }
  bool annotationSnapshotCurrent(AnnotationKind, uint64_t) const override;
  bool snapshot(AnnotationKind, const storage::JournalEntry&, AnnotationSnapshot&) override;
  bool resolve(AnnotationKind, const AnnotationChange&, std::array<uint8_t, 16>&) override;
  AnnotationProjection& projection(AnnotationKind) override;
  bool issue(std::array<uint8_t, 16>&) override;
  bool known(const AnnotationSpoolBinding&) override;
  // Only the journal owner may call this with a fully validated F07 producer
  // entry. Full BUI1 tuple validation is repeated by the immutable archive.
  // Retain this authority boundary in the physical image symbol check.
  __attribute__((noinline)) bool archive(std::string_view encodedClaim);

 private:
  struct Paths {
    std::array<char, 192> current{}, staging{}, backup{};
    storage::PublishPaths views() const { return {current.data(), staging.data(), backup.data()}; }
  } indexPaths_, replicaPaths_, ledgerPaths_, claimPaths_;
  struct Projection final : AnnotationProjection {
    AnnotationNativeSD& owner;
    AnnotationKind kind;
    Projection(AnnotationNativeSD& o, AnnotationKind k) : owner(o), kind(k) {}
    bool project(const AnnotationRecord&, uint64_t, bool&) override;
    bool projectionReceipt(const AnnotationRecord&, AnnotationRow&) override;
  } highlights_{*this, AnnotationKind::Highlight}, bookmarks_{*this, AnnotationKind::Bookmark};
  struct Rows final : AnnotationRecordReader {
    AnnotationNativeSD& owner;
    size_t ordinal = 0, next = 0;
    explicit Rows(AnnotationNativeSD& o) : owner(o) {}
    const AnnotationRecord* at(size_t) override;
  } rows_{*this};
  struct Keys final : AnnotationKeyReader {
    AnnotationNativeSD& owner;
    AnnotationKey key;
    size_t ordinal = 0, next = 0;
    explicit Keys(AnnotationNativeSD& o) : owner(o) {}
    const AnnotationKey* at(size_t) override;
  } keys_{*this};
  NativeAnnotationBinding binding_;
  storage::SourceFile& file_;
  AnnotationLocator& locator_;
  const char* root_;
  char *record_, *native_;
  size_t capacity_;
  Admission admission_;
  Issuer issuer_;
  Barrier barrier_;
  void* context_;
  std::optional<NativeBookmarkFile> bookmark_;
  std::optional<NativeClippingFile> clipping_;
  std::optional<AnnotationIndex> index_;
  std::optional<AnnotationReplica> replica_;
  std::optional<NativeAnnotationLedger> ledger_;
  std::optional<reader::IdentityArchive> claim_;
  std::array<NativeAnnotationLedgerValue, 2> generations_{};
  std::array<uint64_t, 2> userGenerations_{};
  std::array<bool, 2> complete_{};
  AnnotationRecord row_{};
  AnnotationRow prior_{};
  AnnotationKind kind_ = AnnotationKind::Highlight;
  uint32_t count_ = 0;
  std::array<char, 192> cache_{};
  std::array<char, 100> nativeBackup_{};
  std::array<char, 65> nativeKey_{};
  std::array<char, 33> protocolKey_{};
  std::array<char, 20> date_{};
  Bookmark bookmarkValue_{};
  Clipping clippingValue_{};
  std::string_view passage_;
  storage::Revision before_{}, after_{};
  uint64_t projectionGeneration_ = 0;
  bool prepared_ = false, cleanup_ = false;
  bool initialize();
  bool paths(Paths&, const char*, AnnotationKind, const std::array<uint8_t, 16>* = nullptr);
  NativeAnnotationLedgerKey ledgerKey(AnnotationKind) const;
  bool inventory(AnnotationKind);
  bool replica(AnnotationKind, const std::array<uint8_t, 16>&);
  bool ledger(AnnotationKind);
  bool observe(AnnotationKind);
  bool restoreNative(AnnotationKind, const NativeAnnotationLedgerValue&);
  bool fingerprint(AnnotationKind, storage::Revision&);
  bool present(AnnotationKind, const std::array<uint8_t, 16>&, bool&);
  // Keep capture and inventory counting in separate frames under LTO.
  __attribute__((noinline)) bool capture(AnnotationKind);
  bool captureRow(AnnotationKind, const std::array<uint8_t, 16>&);
  bool load(size_t, AnnotationReplicaInfo&, bool& done);
  bool project(AnnotationKind, const AnnotationRecord&, uint64_t, bool&);
  // Keep native patch metadata out of the reconciliation frame under LTO.
  __attribute__((noinline)) bool applyNative(AnnotationKind, const AnnotationRecord&, uint64_t);
  bool retire(const std::array<uint8_t, 16>&);
  bool receipt(AnnotationKind, const AnnotationRecord&, AnnotationRow&);
  bool uuid(std::string_view, std::array<uint8_t, 16>&) const;
  void nativeKey(const std::array<uint8_t, 16>&);
  bool wireKey(AnnotationRow&);
  static bool admit(void*);
  static bool prepared(void*, const char*, const char*);
  static bool barrier(void*, const char*);
};
static_assert(sizeof(AnnotationNativeSD) <= 16 * 1024);
}  // namespace booksync::server
