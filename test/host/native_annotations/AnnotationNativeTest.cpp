#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "booksync/server/bookorbit/AnnotationNativeSD.h"
using namespace booksync;
namespace {
struct Locator final : server::AnnotationLocator {
  bool allow = true;
  unsigned releases = 0;
  bool bind(std::string_view, std::string_view, Admission, void*) override { return true; }
  bool nativeBookmark(const Bookmark&, char* output, size_t capacity) override {
    if (!allow) return false;
    std::snprintf(output, capacity, "/body/DocFragment[1]/body/p[1]/text().0");
    return true;
  }
  bool nativeHighlight(const Clipping&, char* start, char* end, size_t capacity) override {
    if (!allow) return false;
    std::snprintf(start, capacity, "/body/DocFragment[1]/body/p[1]/text().0");
    std::snprintf(end, capacity, "/body/DocFragment[1]/body/p[1]/text().5");
    return true;
  }
  bool bookmark(std::string_view xp, Bookmark& value) override {
    if (!allow || xp.empty()) return false;
    value.spineIndex = 0;
    value.paragraphIndex = 1;
    return true;
  }
  bool highlight(std::string_view start, std::string_view end, Clipping& value) override {
    if (!allow || start.empty() || end.empty()) return false;
    value.spineIndex = 0;
    value.sourceStart = 0;
    value.sourceEnd = 5;
    return true;
  }
  void release() override { ++releases; }
};
class AnnotationNativeTest : public testing::Test {
 protected:
  server::NativeAnnotationBinding binding;
  storage::BindingView source;
  std::unique_ptr<storage::SourceFile> file;
  std::unique_ptr<server::AnnotationNativeSD> native;
  Locator locator;
  std::array<char, 32768> a{}, b{};
  bool allow = true;
  uint8_t next = 20;
  static bool admit(void* p) { return static_cast<AnnotationNativeTest*>(p)->allow; }
  static bool issue(void* p, std::array<uint8_t, 16>& id) {
    id.fill(0);
    id[0] = static_cast<AnnotationNativeTest*>(p)->next++;
    return true;
  }
  static bool barrier(void*, const char*) { return Storage.syncFilesystem(); }
  void SetUp() override {
    card = {};
    card.oneReader = true;
    binding.scope = {"server-token", "account-token"};
    binding.source.book.bytes[0] = 1;
    binding.source.edition.bytes[0] = 2;
    binding.source.revision.bytes[0] = 3;
    binding.path = "/books/fixture.epub";
    binding.title = "Title";
    binding.author = "Author";
    binding.document = "book-1/file-1/hash-token";

    source = {binding.scope, {}, binding.path, binding.source};
    file = std::make_unique<storage::SourceFile>(source, admit, this);
    reset();
  }
  void reset() {
    native = std::make_unique<server::AnnotationNativeSD>(binding, *file, locator, "/.booksync/annotations", a.data(),
                                                          b.data(), a.size(), admit, issue, barrier, this);
  }
  std::array<uint8_t, 16> id(uint8_t n) {
    std::array<uint8_t, 16> result{};
    result[0] = n;
    return result;
  }
  server::AnnotationRecord incoming(uint64_t serverId = 1) {
    server::AnnotationRecord result;
    result.origin = server::AnnotationOrigin::Remote;
    result.nativeId = id(5);
    result.change.row.serverId = serverId;
    result.change.row.version = 1;
    result.change.row.datetime = "2026-01-01 01:02:03";
    result.change.row.start = "/body/DocFragment[1]/body/p[1]/text().0";
    result.change.row.end = "/body/DocFragment[1]/body/p[1]/text().5";
    result.change.row.format = "xpointer";
    result.change.row.text = "hello";
    return result;
  }
  server::AnnotationSnapshot snapshot(server::AnnotationKind kind) {
    server::AnnotationSnapshot result;
    EXPECT_TRUE(native->snapshot(kind, {}, result));
    return result;
  }
  void claim(server::AnnotationKind kind, const std::array<uint8_t, 16>& uuid) {
    reader::IdentityClaim value{1, binding.scope, binding.source, uuid, static_cast<reader::IdentityKind>(kind)};
    std::array<char, reader::IdentityClaimCodec::MaxBytes> bytes{};
    std::string_view encoded;
    ASSERT_TRUE(reader::IdentityClaimCodec::encode(value, bytes.data(), bytes.size(), encoded));
    ASSERT_TRUE(native->archive(encoded));
  }
  void bookmark(const std::array<uint8_t, 16>& uuid) {
    NativeBookmarkFile file(binding.path, binding.title, binding.author);
    NativeBookmarkFile::Patch patch;
    patch.id = uuid;
    patch.nativeGeneration = 0;
    patch.value.paragraphIndex = 1;
    patch.value.timestamp = 1767229323;
    ASSERT_TRUE(file.apply(patch, {this, admit, [](void*, const char*, const char*) { return true; }, barrier}));
  }
};
TEST_F(AnnotationNativeTest, EmptyBothKindsBecomeKnownOnlyAfterPositiveCompletion) {
  for (auto kind : {server::AnnotationKind::Highlight, server::AnnotationKind::Bookmark}) {
    auto capture = snapshot(kind);
    EXPECT_EQ(capture.state.rows, 0u);
    EXPECT_EQ(capture.state.keys, 0u);
    EXPECT_FALSE(capture.state.flags & 32);
    EXPECT_TRUE(native->annotationSnapshotCurrent(kind, capture.state.nativeGeneration));
  }
  server::AnnotationSpoolBinding frozen{binding.scope, binding.source};
  ASSERT_TRUE(native->known(frozen));
  EXPECT_TRUE(snapshot(server::AnnotationKind::Bookmark).state.flags & 32);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationNativeTest, ForeignNativeUuidIsNeverAdoptedWithoutBoundProducerClaim) {
  bookmark(id(5));
  const auto original = card.files;
  auto capture = snapshot(server::AnnotationKind::Bookmark);
  EXPECT_EQ(capture.state.rows, 0u);
  EXPECT_EQ(capture.state.keys, 0u);
  NativeBookmarkFile file(binding.path, binding.title, binding.author);
  EXPECT_EQ(card.files[file.currentPath()], original.at(file.currentPath()));
  claim(server::AnnotationKind::Bookmark, id(5));
  capture = snapshot(server::AnnotationKind::Bookmark);
  ASSERT_EQ(capture.state.rows, 1u);
  ASSERT_EQ(capture.state.keys, 1u);
  const auto* row = capture.rows->at(0);
  ASSERT_NE(row, nullptr);
  EXPECT_EQ(row->nativeId, id(5));
  EXPECT_EQ(row->change.row.key.size(), 32u);
  EXPECT_EQ(row->change.row.datetime, "2026-01-01 01:02:03");
  EXPECT_GT(locator.releases, 0u);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationNativeTest, RemoteHighlightProjectsAndResolvesWithoutBecomingAnOutgoingEcho) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  server::AnnotationRow receipt;
  ASSERT_TRUE(native->projection(server::AnnotationKind::Highlight).projectionReceipt(input, receipt));
  EXPECT_EQ(receipt.text, "hello");
  capture = snapshot(server::AnnotationKind::Highlight);
  EXPECT_EQ(capture.state.rows, 0u);
  EXPECT_EQ(capture.state.keys, 1u);
  std::array<uint8_t, 16> resolved{};
  ASSERT_TRUE(native->resolve(server::AnnotationKind::Highlight, input.change, resolved));
  EXPECT_EQ(resolved, input.nativeId);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationNativeTest, UnsupportedRemoteHighlightRetainsIdentityAndWithholdsCompleteKeys) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  input.change.row.format = "page";
  bool applied = true;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  EXPECT_FALSE(applied);
  capture = snapshot(server::AnnotationKind::Highlight);
  EXPECT_FALSE(native->annotationSnapshotCurrent(server::AnnotationKind::Highlight, capture.state.nativeGeneration));
  std::array<uint8_t, 16> resolved{};
  ASSERT_TRUE(native->resolve(server::AnnotationKind::Highlight, input.change, resolved));
  EXPECT_EQ(resolved, input.nativeId);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationNativeTest, RevokedAdmissionDoesNotMutateOrAcknowledge) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  const auto before = card.files;
  allow = false;
  auto input = incoming();
  bool applied = true;
  EXPECT_FALSE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  EXPECT_FALSE(applied);
  EXPECT_EQ(card.files, before);
}
TEST_F(AnnotationNativeTest, PartialEditPreservesPassageRawLocatorAndPinnedIntentBytes) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  input.change.op = server::AnnotationOp::Edit;
  input.change.row = {};
  input.change.row.serverId = 1;
  input.change.row.version = 2;
  input.change.row.fields = server::Text;
  input.change.row.note = "note-token";
  std::string_view encoded;
  ASSERT_TRUE(server::AnnotationRecordCodec::encode(input, b.data(), b.size(), encoded));
  server::AnnotationRecord retained;
  ASSERT_TRUE(server::AnnotationRecordCodec::decode(encoded, retained));
  const std::string raw(encoded);
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(retained, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  EXPECT_EQ(std::string(encoded), raw);
  server::AnnotationRow receipt;
  ASSERT_TRUE(native->projection(server::AnnotationKind::Highlight).projectionReceipt(retained, receipt));
  EXPECT_EQ(receipt.text, "hello");
  EXPECT_EQ(receipt.note, "note-token");
  EXPECT_EQ(receipt.start, "/body/DocFragment[1]/body/p[1]/text().0");
  EXPECT_EQ(std::string(encoded), raw);
}
TEST_F(AnnotationNativeTest, RepeatDeleteAcknowledgesPositiveAbsenceAndNeverTouchesForeignRows) {
  bookmark(id(9));
  auto capture = snapshot(server::AnnotationKind::Bookmark);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Bookmark).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  input.change.op = server::AnnotationOp::Delete;
  input.change.row.version = 2;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Bookmark).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  const auto before = card.files;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Bookmark).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  EXPECT_EQ(card.files, before);
  NativeBookmarkFile reader(binding.path, binding.title, binding.author);
  Bookmark value{};
  std::array<uint8_t, 16> uuid;
  uint64_t generation;
  bool done = false;
  ASSERT_TRUE(reader.read(0, value, uuid, generation, done));
  EXPECT_EQ(uuid, id(9));
  ASSERT_TRUE(reader.read(1, value, uuid, generation, done));
  EXPECT_TRUE(done);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationNativeTest, AccountSwitchLeavesOtherAccountsNativeRowsAndMappingUnowned) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  binding.scope.account = "different-account";
  reset();
  capture = snapshot(server::AnnotationKind::Highlight);
  EXPECT_EQ(capture.state.rows, 0u);
  EXPECT_EQ(capture.state.keys, 0u);
  std::array<uint8_t, 16> resolved{};
  ASSERT_TRUE(native->resolve(server::AnnotationKind::Highlight, input.change, resolved));
  EXPECT_EQ(resolved, id(0));
  EXPECT_FALSE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  EXPECT_FALSE(applied);
}
TEST_F(AnnotationNativeTest, EveryPublicationCutReplaysOneIndependentNativeSlot) {
  const auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  card.disk = card.files;
  const auto initial = card.files;
  card.events.clear();
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  const auto events = card.events.size();
  const auto eventNames = card.events;
  size_t recovered = 0;
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < events; ++cut) {
      card = {};
      card.oneReader = true;
      card.files = card.disk = initial;
      card.eager = eager;
      reset();
      card.stop = int(cut);
      try {
        native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied);
      } catch (const PowerCut&) {
      }
      card.restart();
      reset();
      applied = false;
      bool ok =
          native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied);
      if (!ok) {
        ADD_FAILURE() << "Unreconciled cut " << cut << " eager " << eager << " event " << eventNames[cut];
        for (const auto& [path, bytes] : card.files)
          std::fprintf(stderr, "%s %zu %.4s\n", path.c_str(), bytes.size(), bytes.c_str());
        break;
      }
      ASSERT_TRUE(applied);
      auto nextCapture = snapshot(server::AnnotationKind::Highlight);
      EXPECT_EQ(nextCapture.state.rows, 0u);
      EXPECT_EQ(nextCapture.state.keys, 1u);
      EXPECT_EQ(card.handles, 0);
      ++recovered;
    }
  EXPECT_EQ(recovered, 2 * events);
  RecordProperty("interruption_cases", int(recovered));
}

TEST_F(AnnotationNativeTest, ExistingEditAndDeletionRecoverEveryPublicationCut) {
  size_t total = 0;
  for (auto kind : {server::AnnotationKind::Highlight, server::AnnotationKind::Bookmark}) {
    card = {};
    card.oneReader = true;
    reset();
    const auto capture = snapshot(kind);
    auto input = incoming();
    bool applied = false;
    ASSERT_TRUE(native->projection(kind).project(input, capture.state.nativeGeneration, applied));
    ASSERT_TRUE(applied);
    const auto original = card.files;
    for (auto operation : {server::AnnotationOp::Edit, server::AnnotationOp::Delete}) {
      card = {};
      card.oneReader = true;
      card.files = card.disk = original;
      reset();
      input.change.op = operation;
      input.change.row.version = 2;
      input.change.row.note = "edited-note";
      card.events.clear();
      ASSERT_TRUE(native->projection(kind).project(input, capture.state.nativeGeneration, applied));
      ASSERT_TRUE(applied);
      const auto names = card.events;
      for (bool eager : {false, true})
        for (size_t cut = 0; cut < names.size(); ++cut) {
          card = {};
          card.oneReader = true;
          card.files = card.disk = original;
          card.eager = eager;
          reset();
          card.stop = int(cut);
          try {
            native->projection(kind).project(input, capture.state.nativeGeneration, applied);
          } catch (const PowerCut&) {
          }
          card.restart();
          reset();
          applied = false;
          bool ok = native->projection(kind).project(input, capture.state.nativeGeneration, applied);
          if (!ok)
            for (const auto& [path, bytes] : card.files)
              std::fprintf(stderr, "%s %zu %.4s flags=%u\n", path.c_str(), bytes.size(), bytes.c_str(),
                           bytes.size() > 12 ? unsigned(uint8_t(bytes[12])) : 0);
          ASSERT_TRUE(ok) << "kind " << int(kind) << " op " << int(operation) << " cut " << cut << " eager " << eager
                          << " event " << names[cut];
          ASSERT_TRUE(applied);
          auto current = snapshot(kind);
          EXPECT_EQ(current.state.keys, operation == server::AnnotationOp::Delete ? 0u : 1u);
          EXPECT_EQ(current.state.rows, 0u);
          EXPECT_EQ(card.handles, 0);
          EXPECT_LE(card.maxReaders, 1);
          ++total;
        }
    }
  }
  EXPECT_GT(total, 1000u);
  RecordProperty("interruption_cases", int(total));
}

TEST_F(AnnotationNativeTest, SameServerVersionWithConflictingValuesCannotBeAcknowledged) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  const auto original = card.files;
  input.change.row.text = "conflicting-passage";
  EXPECT_FALSE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  EXPECT_FALSE(applied);
  EXPECT_EQ(card.files, original);
}

TEST_F(AnnotationNativeTest, ScopedNativeDeletionQueueRetiresOnlyAfterKnownCompleteCaptureIsAcknowledged) {
  auto capture = snapshot(server::AnnotationKind::Highlight);
  snapshot(server::AnnotationKind::Bookmark);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, capture.state.nativeGeneration, applied));
  server::AnnotationSpoolBinding frozen{binding.scope, binding.source};
  ASSERT_TRUE(native->known(frozen));
  NativeClippingFile reader(binding.path, binding.title, binding.author, b.data() + 8192, b.size() - 8192);
  std::string bytes;
  auto pod = [&](auto value) { bytes.append(reinterpret_cast<const char*>(&value), sizeof(value)); };
  auto field = [&](std::string_view value) {
    pod(uint32_t(value.size()));
    bytes.append(value);
  };
  pod(uint8_t(7));
  pod(uint16_t(0));
  field(binding.title);
  field(binding.author);
  field(binding.path);
  pod(uint16_t(1));
  field("NP1:000000000000:05000000000000000000000000000000");
  card.files[reader.currentPath()] = bytes;
  card.disk = card.files;
  reset();
  capture = snapshot(server::AnnotationKind::Highlight);
  snapshot(server::AnnotationKind::Bookmark);
  ASSERT_EQ(capture.state.keys, 0u);
  ASSERT_TRUE(capture.state.flags & 32);
  ASSERT_TRUE(native->annotationSnapshotCurrent(server::AnnotationKind::Highlight, capture.state.nativeGeneration));
  bool done = false;
  std::string_view key;
  ASSERT_TRUE(reader.deletion(0, key, done));
  ASSERT_FALSE(done);
  const auto queued = card.files;
  card.events.clear();
  ASSERT_TRUE(native->known(frozen));
  const auto events = card.events;
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < events.size(); ++cut) {
      card = {};
      card.oneReader = true;
      card.files = card.disk = queued;
      card.eager = eager;
      reset();
      snapshot(server::AnnotationKind::Highlight);
      snapshot(server::AnnotationKind::Bookmark);
      card.events.clear();
      card.stop = int(cut);
      try {
        native->known(frozen);
      } catch (const PowerCut&) {
      }
      card.restart();
      reset();
      auto recovered = snapshot(server::AnnotationKind::Highlight);
      snapshot(server::AnnotationKind::Bookmark);
      ASSERT_TRUE(native->known(frozen)) << "retirement cut " << cut << " eager " << eager << " event " << events[cut];
      NativeClippingFile checked(binding.path, binding.title, binding.author, b.data() + 8192, b.size() - 8192);
      bool end = false;
      std::string_view retained;
      ASSERT_TRUE(checked.deletion(0, retained, end));
      ASSERT_TRUE(end);
      EXPECT_EQ(recovered.state.keys, 0u);
      EXPECT_EQ(card.handles, 0);
    }
  reset();
  snapshot(server::AnnotationKind::Highlight);
  snapshot(server::AnnotationKind::Bookmark);
  ASSERT_TRUE(native->known(frozen));
  NativeClippingFile after(binding.path, binding.title, binding.author, b.data() + 8192, b.size() - 8192);
  ASSERT_TRUE(after.deletion(0, key, done));
  EXPECT_TRUE(done);
  EXPECT_EQ(card.handles, 0);
  reset();
  auto finalCapture = snapshot(server::AnnotationKind::Highlight);
  EXPECT_TRUE(
      native->annotationSnapshotCurrent(server::AnnotationKind::Highlight, finalCapture.state.nativeGeneration));
  EXPECT_EQ(finalCapture.state.keys, 0u);
}

TEST_F(AnnotationNativeTest, DurableWorkspaceUsesConcreteNativeProviderAcrossEveryApplicationCut) {
  class Login final : public AuthAdapter {
   public:
    AuthCapabilities authCapabilities() const override { return {false, true, false, false}; }
    AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 42}; }
  } login;
  Account account(login);
  CredentialCapture credential;
  char secret[] = "synthetic";
  ASSERT_TRUE(credential.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", secret, sizeof(secret) - 1));
  ASSERT_EQ(account.restoreLogin(credential, account.snapshot().ticket), AuthError::None);
  const std::string book = "synthetic closed EPUB bytes";
  card.files[std::string(binding.path)] = book;
  SHA256(reinterpret_cast<const uint8_t*>(book.data()), book.size(), binding.source.revision.bytes.data());
  source.source = binding.source;
  file = std::make_unique<storage::SourceFile>(source, admit, this);
  reset();
  storage::LifecycleJournal journal({"/journal", "/journal.tmp", "/journal.bak"});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  reader::Capture capture(journal);
  ASSERT_EQ(capture.open(binding.path, 1, {binding.source, binding.scope, "opaque"}), storage::JournalResult::Ok);
  ASSERT_EQ(capture.update({}, true), storage::JournalResult::Ok);
  std::array<char, 4096> bytes;
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(capture.id(), entry, bytes.data(), bytes.size()), storage::JournalResult::Ok);
  entry.adapter = binding.scope.server;
  entry.owner = binding.scope.account;
  server::MatchCheckpoint match;
  match.source = binding.source;
  auto workspace = [&]() {
    return std::make_unique<server::AnnotationWorkspaceSD>(account, binding.scope, *file, *native,
                                                           "/.booksync/workspace", a.data(), b.data(), a.size());
  };
  std::unique_ptr<server::AnnotationWorkspaceSD> owner;
  server::AnnotationCapture captured;
  server::AnnotationProgress progress;
  server::AnnotationPending pending;
  auto record = incoming();
  for (auto operation : {server::AnnotationOp::Add, server::AnnotationOp::Edit, server::AnnotationOp::Delete}) {
    owner.reset();
    entry.id += 100;
    record.change.op = operation;
    record.change.row.version = uint64_t(operation) + 1;
    reset();
    owner = workspace();
    ASSERT_TRUE(owner->begin(entry, match, captured));
    ASSERT_TRUE(owner->load(server::AnnotationKind::Highlight, progress, pending));
    server::AnnotationReply reply{server::MatchResult::Ok, &record.change, 1, false};
    ASSERT_TRUE(owner->stage(server::AnnotationKind::Highlight, reply, {0, true}));
    card.disk = card.files;
    const auto baseline = card.files;
    auto apply = [&]() {
      owner.reset();
      reset();
      owner = workspace();
      if (!owner->begin(entry, match, captured) || !owner->load(server::AnnotationKind::Highlight, progress, pending))
        return false;
      server::AnnotationApplied result;
      if (!owner->apply(server::AnnotationKind::Highlight, pending, result) || result.count != 1 || !result.reader)
        return false;
      const auto* receipt = result.reader->at(0);
      return receipt && receipt->applied && !receipt->verified;
    };
    card.events.clear();
    ASSERT_TRUE(apply());
    const auto events = card.events;
    for (bool eager : {false, true})
      for (size_t cut = 0; cut < events.size(); ++cut) {
        owner.reset();
        card = {};
        card.oneReader = true;
        card.files = card.disk = baseline;
        card.eager = eager;
        card.stop = int(cut);
        try {
          apply();
        } catch (const PowerCut&) {
        }
        card.restart();
        ASSERT_TRUE(apply()) << "workspace op " << int(operation) << " cut " << cut << " eager " << eager << " event "
                             << events[cut];
        EXPECT_EQ(card.handles, 0);
        EXPECT_LE(card.maxReaders, 1);
      }
    ASSERT_TRUE(owner->finish(server::AnnotationKind::Highlight, {0, true}));
  }
}

TEST_F(AnnotationNativeTest, MovingAnExistingLocatorRegeneratesItsCompleteKey) {
  bookmark(id(5));
  claim(server::AnnotationKind::Bookmark, id(5));
  auto captured = snapshot(server::AnnotationKind::Bookmark);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Bookmark).project(input, captured.state.nativeGeneration, applied));
  captured = snapshot(server::AnnotationKind::Bookmark);
  const auto* old = captured.keys->at(0);
  ASSERT_NE(old, nullptr);
  const std::string previous(old->key);
  input.change.op = server::AnnotationOp::Edit;
  input.change.row.version = 2;
  input.change.row.start = "/body/DocFragment[1]/body/p[1]/text().1";
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Bookmark).project(input, captured.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  captured = snapshot(server::AnnotationKind::Bookmark);
  const auto* current = captured.keys->at(0);
  ASSERT_NE(current, nullptr);
  EXPECT_NE(current->key, previous);
}

TEST_F(AnnotationNativeTest, OversizedRemotePassageIsRetainedAsUnappliedInsteadOfAnUncertainNativeWrite) {
  auto captured = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  const std::string passage(5000, 'x');
  input.change.row.text = passage;
  bool applied = true;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, captured.state.nativeGeneration, applied));
  EXPECT_FALSE(applied);
  captured = snapshot(server::AnnotationKind::Highlight);
  EXPECT_FALSE(native->annotationSnapshotCurrent(server::AnnotationKind::Highlight, captured.state.nativeGeneration));
}
TEST_F(AnnotationNativeTest, RemoteNativeProjectionRetainsKnownTimeAndChapterMetadata) {
  auto captured = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  input.change.row.chapter = "Chapter token";
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, captured.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  NativeClippingFile reader(binding.path, binding.title, binding.author, b.data() + 8192, b.size() - 8192);
  Clipping row;
  std::string_view passage, key;
  bool done = false;
  ASSERT_TRUE(reader.read(0, row, passage, key, done));
  ASSERT_FALSE(done);
  EXPECT_EQ(row.timestamp, 1767229323u);
  EXPECT_STREQ(row.chapterTitle, "Chapter token");
}

}  // namespace
TEST_F(AnnotationNativeTest, AppliedReplayRepairsAnInventoryNotYetPublishedBeforeAcknowledgement) {
  auto captured = snapshot(server::AnnotationKind::Highlight);
  auto input = incoming();
  bool applied = false;
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, captured.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  // A cut after native/replica commit but before initial inventory publication
  // retains the durable operation. Replay must publish routing before its ack,
  // including when a later change arrives in the same exchange round.
  for (auto it = card.files.begin(); it != card.files.end();) {
    if (it->first.ends_with("/index") || it->first.ends_with("/index.bak"))
      it = card.files.erase(it);
    else
      ++it;
  }
  reset();
  ASSERT_TRUE(
      native->projection(server::AnnotationKind::Highlight).project(input, captured.state.nativeGeneration, applied));
  ASSERT_TRUE(applied);
  std::array<uint8_t, 16> resolved{};
  ASSERT_TRUE(native->resolve(server::AnnotationKind::Highlight, input.change, resolved));
  EXPECT_EQ(resolved, input.nativeId);
}

TEST_F(AnnotationNativeTest, WorkspaceRejectsAProviderBoundToAnotherSourceBeforeCreatingAuthority) {
  class Login final : public AuthAdapter {
   public:
    AuthCapabilities authCapabilities() const override { return {false, true, false, false}; }
    AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 42}; }
  } login;
  Account account(login);
  CredentialCapture credential;
  char secret[] = "synthetic";
  ASSERT_TRUE(credential.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", secret, sizeof(secret) - 1));
  ASSERT_EQ(account.restoreLogin(credential, account.snapshot().ticket), AuthError::None);
  const std::string book = "synthetic closed source";
  card.files[std::string(binding.path)] = book;
  SHA256(reinterpret_cast<const uint8_t*>(book.data()), book.size(), source.source.revision.bytes.data());
  file = std::make_unique<storage::SourceFile>(source, admit, this);
  storage::LifecycleJournal journal({"/journal", "/journal.tmp", "/journal.bak"});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  reader::Capture capture(journal);
  ASSERT_EQ(capture.open(binding.path, 1, {source.source, binding.scope, "opaque"}), storage::JournalResult::Ok);
  ASSERT_EQ(capture.update({}, true), storage::JournalResult::Ok);
  std::array<char, 4096> bytes;
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(capture.id(), entry, bytes.data(), bytes.size()), storage::JournalResult::Ok);
  entry.adapter = binding.scope.server;
  entry.owner = binding.scope.account;
  server::MatchCheckpoint match;
  match.source = source.source;
  binding.source = source.source;
  const auto correct = binding;
  const auto before = card.files;
  for (unsigned field = 0; field < 7; ++field) {
    binding = correct;
    if (field == 0) binding.source.book.bytes[0]++;
    if (field == 1) binding.source.edition.bytes[0]++;
    if (field == 2) binding.source.revision.bytes[0]++;
    if (field == 3) binding.scope.server = "foreign-server";
    if (field == 4) binding.scope.account = "foreign-account";
    if (field == 5) binding.path = "/books/different.epub";
    if (field == 6) binding.path = "/books/FIXTURE.epub";
    reset();
    server::AnnotationWorkspaceSD workspace(account, source.scope, *file, *native, "/.booksync/workspace", a.data(),
                                            b.data(), a.size());
    server::AnnotationCapture result;
    EXPECT_FALSE(workspace.begin(entry, match, result)) << "binding field " << field;
    EXPECT_EQ(card.files, before);
  }
}
