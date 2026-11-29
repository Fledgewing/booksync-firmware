// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AnnotationSpool.h"

namespace booksync::server {
// One durable native operation. Both spools use the same full binding and kind,
// but distinct, create-only paths selected by entry/round/row. No native write
// is permitted before the intent (including independent UUID) is durable.
class AnnotationProjection {
 public:
  virtual ~AnnotationProjection() = default;
  // Exact scoped UUID only; replay must be idempotent, preserve unrelated rows
  // and recheck native user generation/source/closed-reader admission. False
  // means uncertain or unavailable, not an applied:false acknowledgement.
  virtual bool project(const AnnotationRecord&, uint64_t nativeGeneration, bool& applied) = 0;
  // Canonical acknowledgement fields after a successful durable projection.
  // A partial edit can preserve an existing datetime/locator/passage. Retain
  // those merged values in the result while reply/intent keep the raw input.
  // Views outlive both result-publication passes. Identity/version stay fixed.
  virtual bool projectionReceipt(const AnnotationRecord& intent, AnnotationRow& row) {
    row = intent.change.row;
    return true;
  }
};
class AnnotationApplication final : private AnnotationRecordReader {
 public:
  using Issue = bool (*)(void*, std::array<uint8_t, 16>&);
  AnnotationApplication(AnnotationSpool& intent, AnnotationSpool& result, AnnotationProjection& projection, Issue issue,
                        void* context)
      : intent_(intent), result_(result), projection_(projection), issue_(issue), context_(context) {}
  // Incoming views must be disjoint from intent scratch. Result scratch may
  // reuse the incoming reply buffer: it is read only after the intent is checked.
  // Existing identity comes from a fully scoped, unambiguous replica mapping, never from
  // coordinates alone. Zero requests independent issuance. On success the
  // receipt borrows result scratch until its next operation.
  // Preserve the closed-file application boundary in optimized image evidence.
  __attribute__((noinline)) bool run(const AnnotationRecord& incoming, const AnnotationSpoolState&, AnnotationReceipt&);

 private:
  AnnotationSpool& intent_;
  AnnotationSpool& result_;
  AnnotationProjection& projection_;
  Issue issue_;
  void* context_;
  AnnotationRecord value_{};
  const AnnotationRecord* at(size_t index) override { return index == 0 ? &value_ : nullptr; }
};
}  // namespace booksync::server
