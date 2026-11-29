#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>

#include "booksync/services/DustCapture.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/storage/Index.h"
using namespace booksync;
namespace {
DustCapture* source = nullptr;
}
TEST(DustLibrary, PublicationAndNextAreCachedAndStorageRunsOnlyOnWorker) {
  leaveLocalLibrary();
  card = {};
  storage::Index index({"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                       "/.booksync/device.a", "/.booksync/device.b");
  ASSERT_TRUE(index.begin({1, 1, 0, 0}));
  storage::IndexRecord row;
  std::strcpy(row.path.data(), "/book.epub");
  std::strcpy(row.title.data(), "Synthetic local book");
  ASSERT_TRUE(index.append(row));
  ASSERT_TRUE(index.commit());
  card.files["/book.epub"] = "abc";
  storage::LifecycleJournal journal(
      {"/.booksync/dust.journal", "/.booksync/dust.journal.tmp", "/.booksync/dust.journal.bak"});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(
      journal,
      [](void*, uint8_t* bytes, size_t n) {
        std::memset(bytes, 7, n);
        return true;
      },
      nullptr);
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server");
  std::strcpy(spec.account.data(), "account");
  std::strcpy(spec.path.data(), "/book.epub");
  spec.identity.book.bytes[0] = 1;
  spec.identity.edition.bytes[0] = 2;
  SHA256(reinterpret_cast<const uint8_t*>("abc"), 3, spec.identity.revision.bytes.data());
  spec.bytes = 3;
  spec.sizeKnown = true;
  ASSERT_TRUE(capture.acquired(spec));
  source = &capture;
  bindDustSource([]() { return source; }, nullptr);
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.dust = true;
  ASSERT_TRUE(offlineLibrary().requestBatch(batch));
  DustWidget value;
  for (unsigned tick = 0; tick < 4000; ++tick) {
    workLocalLibrary();
    offlineLibrary().readDust(value);
    if (value.status.state == TimeCardState::Ready) break;
  }
  ASSERT_EQ(value.status.state, TimeCardState::Ready);
  EXPECT_EQ(value.files, 1u);
  const auto events = card.events.size();
  offlineLibrary().readDust(value);
  ASSERT_TRUE(offlineLibrary().nextDust(value.nextToken));
  EXPECT_EQ(card.events.size(), events);
  EXPECT_FALSE(offlineLibrary().nextDust(value.nextToken));
  leaveLocalLibrary();
  source = nullptr;
  bindDustSource(nullptr, nullptr);
  offlineLibrary().readDust(value);
  EXPECT_EQ(value.status.state, TimeCardState::NotSaved);
  EXPECT_EQ(value.nextToken, 0u);
}
