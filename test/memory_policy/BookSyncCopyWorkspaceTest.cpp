#include <gtest/gtest.h>

#include <array>

#include "booksync/server/bookorbit/CopyWorkspace.h"
using booksync::server::CopyWorkspace;
namespace {
struct Data {
  static inline unsigned destroyed = 0;
  std::array<char, 5504> scratch{};
  ~Data() { ++destroyed; }
};
}  // namespace
TEST(BookSyncCopyWorkspace, SyncScratchNeverSpendsInternalRamOnPsramTargets) {
  fakeheap::reset();
  Data::destroyed = 0;
  {
    CopyWorkspace<Data> owner;
    ASSERT_TRUE(owner.init());
    EXPECT_EQ(byteBufferPool(owner.get()), MemoryPool::Psram);
    EXPECT_EQ(fakeheap::live.size(), 1u);
    owner->scratch.back() = 'x';
    owner.reset();
    EXPECT_EQ(Data::destroyed, 1u);
    EXPECT_TRUE(fakeheap::live.empty());
  }
  EXPECT_EQ(Data::destroyed, 1u);
}
TEST(BookSyncCopyWorkspace, PsramFailureFailsClosedWithoutInternalFallback) {
  fakeheap::reset();
  fakeheap::external.fail = 1;
  CopyWorkspace<Data> owner;
  EXPECT_FALSE(owner.init());
  EXPECT_FALSE(owner);
  EXPECT_TRUE(fakeheap::live.empty());
}
