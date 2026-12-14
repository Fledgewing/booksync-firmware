#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>

#include "booksync/reader/Capture.h"
#include "booksync/server/bookorbit/MatchBindings.h"
using namespace booksync;
using namespace booksync::server;
using namespace booksync::storage;
namespace {
constexpr ScopeView scope{"server-a", "account-a"};
bool allowed(void* p) { return *static_cast<bool*>(p); }
class MatchBindingsTest : public testing::Test {
 protected:
  bool admitted = true;
  SourceIdentity source{{{1}}, {{2}}, {}};
  LifecycleJournal queue{{"/queue", "/queue.tmp", "/queue.bak"}};
  std::array<char, 6000> entryBytes{}, scratch{};
  std::string checkpoint;
  JournalEntry entry;
  CatalogRow row;
  IndexRecord record;
  void SetUp() override {
    card = {};
    card.files["/book.epub"] = "synthetic edition";
    SHA256(reinterpret_cast<const uint8_t*>("synthetic edition"), 17, source.revision.bytes.data());
    ASSERT_EQ(queue.recover(), JournalResult::Ok);
    reader::Capture capture(queue);
    ASSERT_EQ(capture.inspect("/book.epub", 1, {source, scope, "proof"}, {}), JournalResult::Ok);
    ASSERT_EQ(queue.read(capture.id(), entry, entryBytes.data(), entryBytes.size()), JournalResult::Ok);
    checkpoint.assign(LifecycleMatch::HeaderBytes, 0);
    std::memcpy(checkpoint.data(), "BSM1", 4);
    std::memcpy(checkpoint.data() + 4, source.book.bytes.data(), 16);
    std::memcpy(checkpoint.data() + 20, source.edition.bytes.data(), 16);
    std::memcpy(checkpoint.data() + 36, source.revision.bytes.data(), 32);
    checkpoint[68] = 7;
    checkpoint[76] = 9;
    checkpoint[84] = 1;
    std::memcpy(checkpoint.data() + 85, "0123456789abcdef0123456789abcdef", 32);
    checkpoint[117] = char(entry.checkpoint.size());
    checkpoint[118] = char(entry.checkpoint.size() >> 8);
    checkpoint.append(entry.checkpoint);
    entry.checkpoint = checkpoint;
    entry.acknowledged = 1;
    std::strcpy(row.alias.data(), "7");
  }
};
}  // namespace
TEST_F(MatchBindingsTest, WorkerNegativeInventorySkipsMissingRegistriesAndInvalidatesOnReceiptWrite) {
  static_assert(sizeof(MatchBindings) <= 512);
  card.files["/.booksync/scope-fixture"] = "directory exists";
  MatchBindings bindings(scope, allowed, &admitted);
  bindings.enableRegistryHints();
  ASSERT_TRUE(bindings.prepareRegistryHints());
  const auto lookups = card.lookups;
  for (unsigned n = 1; n <= 10020; ++n) {
    snprintf(row.alias.data(), row.alias.size(), "%u", n);
    record = {};
    ASSERT_TRUE(bindings.bind(row, record, nullptr, 0));
    EXPECT_EQ(record.source, SourceIdentity{});
    EXPECT_EQ(record.path[0], 0);
  }
  EXPECT_LT(card.lookups - lookups, 10u);
  EXPECT_EQ(card.handles, 0);
  admitted = false;
  EXPECT_FALSE(bindings.bind(row, record, scratch.data(), scratch.size()));
  admitted = true;
  row.alias.fill('x');
  row.alias.back() = 0;
  EXPECT_FALSE(bindings.bind(row, record, scratch.data(), scratch.size()));
  strcpy(row.alias.data(), "7");
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  EXPECT_STREQ(record.path.data(), "/book.epub");
  EXPECT_EQ(card.handles, 0);
  ASSERT_TRUE(bindings.prepareRegistryHints());
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  // A positive routing hint never replaces journal integrity checks.
  for (auto& [path, bytes] : card.files)
    if (path.find("/match-") != path.npos && path.size() >= 8 && path.substr(path.size() - 8) == ".journal")
      bytes[0] ^= 1;
  EXPECT_FALSE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(card.handles, 0);
}
TEST_F(MatchBindingsTest, FailedDirectoryInventoryCannotClaimAbsenceAndCanRetry) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  bindings.enableRegistryHints();
  card.fail = int(card.events.size()) + 1;       // First directory-next after its open.
  ASSERT_TRUE(bindings.prepareRegistryHints());  // Conservative direct-lookup fallback.
  EXPECT_EQ(card.handles, 0);
  card.fail = -1;
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  bindings.enableRegistryHints();
  ASSERT_TRUE(bindings.prepareRegistryHints());
  record = {};
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  EXPECT_EQ(card.handles, 0);
}

TEST_F(MatchBindingsTest, RegistryHintRecognizesBackupAndRechecksAdmission) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  std::string original;
  for (const auto& [path, bytes] : card.files)
    if (path.find("/match-") != path.npos && path.size() >= 8 && path.substr(path.size() - 8) == ".journal")
      original = path;
  ASSERT_FALSE(original.empty());
  card.files[original + ".bak"] = card.files.at(original);
  card.files.erase(original);
  bindings.enableRegistryHints();
  ASSERT_TRUE(bindings.prepareRegistryHints());
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  admitted = false;
  EXPECT_FALSE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(card.handles, 0);
}
TEST(BindingRegistryHint, IncompleteMalformedAndCollidingHintsRemainConservative) {
  static_assert(sizeof(BindingRegistryHint) <= 260);
  BindingRegistryHint hint;
  const std::string key = "match-" + std::string(64, 'a') + ".journal";
  EXPECT_TRUE(hint.possible(key));
  hint.complete();
  EXPECT_TRUE(hint.knownEmpty());
  EXPECT_FALSE(hint.possible(key));
  auto upper = key;
  for (auto& c : upper)
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
  hint.add(upper + ".BAK");
  EXPECT_TRUE(hint.possible(key));
  EXPECT_FALSE(hint.knownEmpty());
  EXPECT_TRUE(hint.possible(key + ".tmp"));
  hint.reset();
  hint.add(key + ".future");
  hint.complete();
  EXPECT_FALSE(hint.knownEmpty());
  EXPECT_TRUE(hint.possible(key));
  hint.reset();
  EXPECT_TRUE(hint.possible(key));
  for (unsigned bit = 0; bit < 2048; ++bit) {
    char block[17];
    snprintf(block, sizeof(block), "%04x000000000000", bit);
    hint.add("match-" + std::string(block) + block + block + block + ".journal.tmp");
  }
  hint.complete();
  EXPECT_TRUE(hint.possible(key));  // Saturation is a false positive, never a missing entry.
  EXPECT_TRUE(hint.possible("unrecognized-routing-name"));
}
TEST_F(MatchBindingsTest, ConfirmedTupleBindsOnlyExactClosedFileAndSurvivesRestart) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  card.restart();
  MatchBindings restored(scope, allowed, &admitted);
  ASSERT_TRUE(restored.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  EXPECT_STREQ(record.path.data(), "/book.epub");
  EXPECT_EQ(card.handles, 0);
}
TEST_F(MatchBindingsTest, ChangedSourceAndOtherAccountNeverBecomeCurrentPathAuthority) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  card.files["/book.epub"] = "changed source";
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, SourceIdentity{});
  EXPECT_EQ(record.path[0], 0);
  MatchBindings other({"server-a", "account-b"}, allowed, &admitted);
  EXPECT_FALSE(other.remember(entry, scratch.data(), scratch.size()));
  ASSERT_TRUE(other.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, SourceIdentity{});
}
TEST_F(MatchBindingsTest, UnacknowledgedAndAliasedScratchCannotCreateReceipts) {
  MatchBindings bindings(scope, allowed, &admitted);
  entry.acknowledged = 0;
  const auto before = card.files;
  EXPECT_FALSE(bindings.remember(entry, scratch.data(), scratch.size()));
  entry.acknowledged = 1;
  EXPECT_FALSE(bindings.remember(entry, entryBytes.data(), entryBytes.size()));
  EXPECT_EQ(card.files, before);
}
TEST_F(MatchBindingsTest, VerifiedReplacementRetainsCanonicalEditionAndRejectsForeignFile) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server-a");
  std::strcpy(spec.account.data(), "account-a");
  std::strcpy(spec.book.data(), "7");
  std::strcpy(spec.file.data(), "9");
  std::strcpy(spec.path.data(), "/book.epub");
  std::strcpy(spec.proof.data(), "abcdef0123456789abcdef0123456789");
  spec.identity = source;
  card.files["/book.epub"] = "verified new edition revision";
  SHA256(reinterpret_cast<const uint8_t*>(card.files["/book.epub"].data()), card.files["/book.epub"].size(),
         spec.identity.revision.bytes.data());
  std::strcpy(spec.file.data(), "10");
  EXPECT_FALSE(bindings.replaced(spec, scratch.data(), scratch.size()));
  std::strcpy(spec.file.data(), "9");
  auto foreign = spec;
  ++foreign.identity.edition.bytes[0];
  EXPECT_FALSE(bindings.replaced(foreign, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.replaced(spec, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.replaced(spec, scratch.data(), scratch.size()));
  card.disk = card.files;
  card.restart();
  uint64_t file = 0;
  MatchBindings restored(scope, allowed, &admitted);
  ASSERT_TRUE(restored.bind(row, record, scratch.data(), scratch.size(), &file));
  EXPECT_EQ(record.source, spec.identity);
  EXPECT_EQ(file, 9u);
  EXPECT_STREQ(record.path.data(), "/book.epub");
}
TEST_F(MatchBindingsTest, ReplacementLinkCutsNeverMintAnotherCanonicalEdition) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server-a");
  std::strcpy(spec.account.data(), "account-a");
  std::strcpy(spec.book.data(), "7");
  std::strcpy(spec.file.data(), "9");
  std::strcpy(spec.path.data(), "/book.epub");
  std::strcpy(spec.proof.data(), "abcdef0123456789abcdef0123456789");
  spec.identity = source;
  card.files["/book.epub"] = "verified new bytes";
  SHA256(reinterpret_cast<const uint8_t*>(card.files["/book.epub"].data()), card.files["/book.epub"].size(),
         spec.identity.revision.bytes.data());
  card.disk = card.files;
  card.events.clear();
  const auto initial = card;
  ASSERT_TRUE(bindings.replaced(spec, scratch.data(), scratch.size()));
  const auto steps = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < steps; ++cut) {
      card = initial;
      card.eager = eager;
      card.stop = int(cut);
      try {
        MatchBindings attempt(scope, allowed, &admitted);
        attempt.replaced(spec, scratch.data(), scratch.size());
      } catch (const PowerCut&) {
      }
      card.restart();
      MatchBindings restored(scope, allowed, &admitted);
      restored.replaced(spec, scratch.data(), scratch.size());
      record = {};
      if (restored.bind(row, record, scratch.data(), scratch.size()) && valid(record.source))
        EXPECT_EQ(record.source, spec.identity) << cut;
      EXPECT_EQ(card.files["/book.epub"], "verified new bytes") << cut;
      EXPECT_EQ(card.handles, 0) << cut;
    }
}
TEST_F(MatchBindingsTest, LocalCopyReceiptNeverClaimsARemoteLifecycleAcknowledgement) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server-a");
  std::strcpy(spec.account.data(), "account-a");
  std::strcpy(spec.book.data(), "7");
  std::strcpy(spec.file.data(), "9");
  std::strcpy(spec.path.data(), "/book.epub");
  std::strcpy(spec.proof.data(), "abcdef0123456789abcdef0123456789");
  spec.identity = source;
  card.files["/book.epub"] = "verified copy bytes";
  SHA256(reinterpret_cast<const uint8_t*>(card.files["/book.epub"].data()), card.files["/book.epub"].size(),
         spec.identity.revision.bytes.data());
  ASSERT_TRUE(bindings.replaced(spec, scratch.data(), scratch.size()));
  Revision route;
  ASSERT_TRUE(SourceFile::lookupDigest({scope.server, scope.account, "7"}, route));
  constexpr char digits[] = "0123456789abcdef";
  char key[65]{};
  for (size_t i = 0; i < 32; ++i) {
    key[2 * i] = digits[route.bytes[i] >> 4];
    key[2 * i + 1] = digits[route.bytes[i] & 15];
  }
  const std::string path = std::string("/.booksync/match-") + key + ".journal";
  const auto temporary = path + ".tmp", backup = path + ".bak";
  LifecycleJournal registry({path.c_str(), temporary.c_str(), backup.c_str()}, {256 * 1024, 8});
  ASSERT_EQ(registry.recover(), JournalResult::Ok);
  bool found = false;
  uint64_t id = 0;
  while (registry.next(scope.server, scope.account, id, id) == JournalResult::Ok) {
    JournalEntry saved;
    ASSERT_EQ(registry.read(id, saved, scratch.data(), scratch.size()), JournalResult::Ok);
    EXPECT_EQ(saved.acknowledged, 0);
    EXPECT_EQ(saved.attempting, 0);
    if (saved.document == "verified-copy") found = true;
  }
  EXPECT_TRUE(found);
}

TEST_F(MatchBindingsTest, FirstAcquisitionLinksWithoutAnExistingReceiptAndSurvivesRestart) {
  MatchBindings bindings(scope, allowed, &admitted);
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server-a");
  std::strcpy(spec.account.data(), "account-a");
  std::strcpy(spec.book.data(), "7");
  std::strcpy(spec.file.data(), "9");
  std::strcpy(spec.path.data(), "/book.epub");
  std::strcpy(spec.proof.data(), "0123456789abcdef0123456789abcdef");
  spec.identity = source;
  ASSERT_TRUE(bindings.acquired(spec, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.acquired(spec, scratch.data(), scratch.size()));
  card.restart();
  MatchBindings restored(scope, allowed, &admitted);
  ASSERT_TRUE(restored.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  EXPECT_STREQ(record.path.data(), "/book.epub");
  spec.identity.edition.bytes[0]++;
  EXPECT_FALSE(restored.acquired(spec, scratch.data(), scratch.size()));
  EXPECT_EQ(card.handles, 0);
}
TEST_F(MatchBindingsTest, FirstAcquisitionCannotReplaceAnExistingBookAssociation) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  DownloadSpec spec;
  std::strcpy(spec.server.data(), "server-a");
  std::strcpy(spec.account.data(), "account-a");
  std::strcpy(spec.book.data(), "7");
  std::strcpy(spec.file.data(), "10");
  std::strcpy(spec.path.data(), "/book.epub");
  std::strcpy(spec.proof.data(), "0123456789abcdef0123456789abcdef");
  spec.identity = source;
  const auto before = card.files;
  EXPECT_FALSE(bindings.acquired(spec, scratch.data(), scratch.size()));
  EXPECT_EQ(card.files, before);
  admitted = false;
  EXPECT_FALSE(bindings.acquired(spec, scratch.data(), scratch.size()));
}
