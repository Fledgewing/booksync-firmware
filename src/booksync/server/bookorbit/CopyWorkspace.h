// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>
namespace booksync::server {
// S3 copy data has strict PSRAM ownership. C3/native retain the original
// fallible unique owner, with no capability-wrapper code or extra allocation.
template <typename T>
class CopyWorkspace final {
 public:
  CopyWorkspace() = default;
  template <typename... Args>
  explicit CopyWorkspace(Args&&... args) {
    init(std::forward<Args>(args)...);
  }
  template <typename... Args>
  bool init(Args&&... args) {
    if (owner_) return false;
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
    owner_.init(MemoryPool::Psram, std::forward<Args>(args)...);
#else
    owner_ = makeUniqueNoThrow<T>(std::forward<Args>(args)...);
#endif
    return bool(owner_);
  }
  void reset() { owner_.reset(); }
  T* get() { return owner_.get(); }
  T* operator->() { return owner_.get(); }
  T& operator*() { return *owner_; }
  explicit operator bool() const { return bool(owner_); }

 private:
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<T> owner_;
#else
  std::unique_ptr<T> owner_;
#endif
};
inline auto copyScratch() {
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
  return makePsramByteBufferNoThrow(6000);
#else
  return makeUniqueNoThrow<char[]>(6000);
#endif
}
}  // namespace booksync::server
