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

// Native inspection owners are below libc's PSRAM preference threshold. Their
// explicit capability must hold for these sizes too, while nested owners live.
TEST(BookSyncCopyWorkspace, SmallNativeOwnersNeverBorrowPacketRam) {
  fakeheap::reset();
  const auto before = fakeheap::internal.free;
  {
    CopyWorkspace<std::array<char, 1136>> walk;
    CopyWorkspace<std::array<char, 2688>> frame;
    CopyWorkspace<std::array<char, 2936>> capture;
    ASSERT_TRUE(walk.init());
    ASSERT_TRUE(frame.init());
    ASSERT_TRUE(capture.init());
    EXPECT_EQ(byteBufferPool(walk.get()), MemoryPool::Psram);
    EXPECT_EQ(byteBufferPool(frame.get()), MemoryPool::Psram);
    EXPECT_EQ(byteBufferPool(capture.get()), MemoryPool::Psram);
    EXPECT_EQ(fakeheap::internal.free, before);
    fakeheap::external.fail = 1;
    CopyWorkspace<std::array<char, 192>> evidence;
    EXPECT_FALSE(evidence.init());
    EXPECT_EQ(fakeheap::internal.free, before);
    EXPECT_EQ(fakeheap::live.size(), 3u);
  }
  EXPECT_TRUE(fakeheap::live.empty());
  EXPECT_EQ(fakeheap::internal.free, before);
}
