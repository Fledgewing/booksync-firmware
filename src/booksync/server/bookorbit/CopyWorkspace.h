// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>
namespace booksync::server {
// One fallible allocation per copy pass. S3 data belongs in PSRAM; allocation
// failure never falls back to a large internal block needed by network tasks.
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
constexpr MemoryPool CopyPool = MemoryPool::Psram;
#else
constexpr MemoryPool CopyPool = MemoryPool::None;
#endif
template <typename T, typename... Args>
bool initCopyWorkspace(HeapObject<T>& owner, Args&&... args) {
  return owner.init(CopyPool, std::forward<Args>(args)...);
}
template <typename T>
class CopyWorkspace final {
 public:
  template <typename... Args>
  explicit CopyWorkspace(Args&&... args) { owner_.init(CopyPool, std::forward<Args>(args)...); }
  void reset() { owner_.reset(); }
  T* get() { return owner_.get(); }
  T* operator->() { return owner_.get(); }
  T& operator*() { return *owner_; }
  explicit operator bool() const { return bool(owner_); }
 private:
  HeapObject<T> owner_;
};

}
