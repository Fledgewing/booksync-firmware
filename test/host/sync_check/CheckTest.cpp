#include <HalStorage.h>
#include <gtest/gtest.h>
#include "booksync/storage/SyncCheck.h"
using namespace booksync::storage;
namespace { constexpr PublishPaths paths{"/check","/check.tmp","/check.bak"}; }
TEST(SyncCheck, SuccessfulCheckRetainsExactScopeAndTimestampAcrossRestart) {
  card={};SyncCheck check(paths,{"server-a","account-a"});uint64_t at=1;
  ASSERT_TRUE(check.load(at));EXPECT_EQ(at,0);
  ASSERT_TRUE(check.save(1795768320));card.restart();
  ASSERT_TRUE(check.load(at));EXPECT_EQ(at,1795768320);
  SyncCheck other(paths,{"server-a","account-b"});
  EXPECT_FALSE(other.load(at));EXPECT_EQ(at,0);
  EXPECT_FALSE(other.save(1795768321));
}
TEST(SyncCheck, UnknownTimeAndDamagedCurrentCannotReplaceSavedEvidence) {
  card={};SyncCheck check(paths,{"server-a","account-a"});
  ASSERT_TRUE(check.save(1795768320));
  EXPECT_FALSE(check.save(0));
  card.files[paths.current][4]^=1;auto before=card.files;
  uint64_t at=99;EXPECT_FALSE(check.load(at));EXPECT_EQ(at,0);
  EXPECT_FALSE(check.save(1795768321));EXPECT_EQ(card.files,before);
}
TEST(SyncCheck, EveryPublicationCutSelectsOldOrNewWholeCheck) {
  card={};SyncCheck check(paths,{"server-a","account-a"});
  ASSERT_TRUE(check.save(1795768320));auto seed=card.disk;card.events.clear();
  ASSERT_TRUE(check.save(1795768321));const auto steps=card.events.size();
  for(bool eager:{false,true})for(size_t cut=0;cut<steps;++cut) {
    SCOPED_TRACE(cut);card={};card.disk=seed;card.restart();card.eager=eager;card.stop=cut;
    EXPECT_THROW(check.save(1795768321),PowerCut);card.restart();
    uint64_t at=0;ASSERT_TRUE(check.load(at));EXPECT_TRUE(at==1795768320||at==1795768321);
  }
}
