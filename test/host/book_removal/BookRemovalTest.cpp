#include <gtest/gtest.h>

#include "booksync/services/BookFileAccess.h"
#include "booksync/services/BookRemoval.h"
using namespace booksync;
namespace {
bool closed = true, idle = true;
uint8_t nonce = 0;
struct BookRemovalTest : testing::Test {
  BookRemoval service;
  BookRemovalRequest request;
  storage::ScopeView scope{"server", "account"};
  void SetUp() override {
    card = {};
    closed = idle = true;
    nonce = 0;
    bindBookFileAccess({[](const char*) { return closed; },
                        [](uint8_t* p, size_t n, void*) {
                          for (size_t i = 0; i < n; ++i) p[i] = ++nonce;
                          return true;
                        },
                        nullptr, []() { return idle; }});
    card.files["/book.epub"] = "book bytes";
    card.files["/book.epub.progress"] = "position";
    card.files["/.crosspoint/epub_hash/bookmarks.bin"] = "bookmarks";
    request.owner = {4, 2};
    request.book = {{1, 2, 3, 0}, 5};
    request.foreground = 9;
    request.operation = 1;
  }
  BookRemovalResult previewRemoval() {
    auto result = service.previewRemoval(request, scope, "/book.epub");
    request.token = result.token;
    ++request.operation;
    return result;
  }
  BookRemovalResult execute(BookRemovalAction action) {
    request.action = action;
    auto result = service.execute(request, scope);
    ++request.operation;
    return result;
  }
  void sidecars() {
    EXPECT_EQ(card.files.at("/book.epub.progress"), "position");
    EXPECT_EQ(card.files.at("/.crosspoint/epub_hash/bookmarks.bin"), "bookmarks");
  }
};
TEST_F(BookRemovalTest, RemovesOnlyPayloadAndUndoRestoresExactPath) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  auto removed = execute(BookRemovalAction::Remove);
  ASSERT_EQ(removed.outcome, BookRemovalOutcome::Removed);
  EXPECT_TRUE(removed.canUndo);
  EXPECT_FALSE(Storage.exists("/book.epub"));
  sidecars();
  EXPECT_EQ(execute(BookRemovalAction::Undo).outcome, BookRemovalOutcome::Undone);
  EXPECT_EQ(card.files.at("/book.epub"), "book bytes");
  sidecars();
  EXPECT_EQ(execute(BookRemovalAction::Undo).outcome, BookRemovalOutcome::Stale);
}
TEST_F(BookRemovalTest, ReleaseReclaimsPayloadAndRetainsSidecars) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  ASSERT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Removed);
  EXPECT_EQ(execute(BookRemovalAction::Release).outcome, BookRemovalOutcome::Released);
  EXPECT_FALSE(Storage.exists("/book.epub"));
  for (const auto& [path, bytes] : card.files) EXPECT_FALSE(path.ends_with(".payload"));
  sidecars();
}
TEST_F(BookRemovalTest, OpenOrReplacingFileCannotPublishOrApplyToken) {
  closed = false;
  EXPECT_EQ(previewRemoval().outcome, BookRemovalOutcome::Blocked);
  closed = true;
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  card.files["/book.epub.tmp"] = "replacement";
  EXPECT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Blocked);
  EXPECT_EQ(card.files.at("/book.epub"), "book bytes");
  sidecars();
}
TEST_F(BookRemovalTest, RevalidatesFileAndRefusesChangedCopyOrForeignScope) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  card.files["/book.epub"] = "new book";
  EXPECT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Error);
  EXPECT_EQ(card.files.at("/book.epub"), "new book");
  scope.account = "other";
  EXPECT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Stale);
}
TEST_F(BookRemovalTest, UndoNeverOverwritesANewerCopyAndRejectsStaleForeground) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  ASSERT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Removed);
  ++request.foreground;
  EXPECT_EQ(execute(BookRemovalAction::Undo).outcome, BookRemovalOutcome::Stale);
  --request.foreground;
  card.files["/book.epub"] = "newer copy";
  EXPECT_EQ(execute(BookRemovalAction::Undo).outcome, BookRemovalOutcome::Error);
  EXPECT_EQ(card.files.at("/book.epub"), "newer copy");
  sidecars();
}
TEST_F(BookRemovalTest, ReadOnlyAdmissionCannotMoveBook) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  card.readOnly = true;
  EXPECT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Error);
  EXPECT_EQ(card.files.at("/book.epub"), "book bytes");
  sidecars();
}
TEST_F(BookRemovalTest, RestartRecoversHeldPayloadWithFreshForegroundToken) {
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  auto old = request.token;
  ASSERT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Removed);
  BookRemoval restarted;
  ++request.foreground;
  auto recovered = restarted.previewRemoval(request, scope, "/book.epub");
  ASSERT_EQ(recovered.outcome, BookRemovalOutcome::Removed);
  EXPECT_NE(recovered.token, old);
  request.token = old;
  request.action = BookRemovalAction::Undo;
  ++request.operation;
  EXPECT_EQ(restarted.execute(request, scope).outcome, BookRemovalOutcome::Stale);
  request.token = recovered.token;
  ++request.operation;
  EXPECT_EQ(restarted.execute(request, scope).outcome, BookRemovalOutcome::Undone);
  sidecars();
}
TEST_F(BookRemovalTest, InterruptedRemoveNeverLosesPayloadOrSidecars) {
  const auto initial = card;
  ASSERT_EQ(previewRemoval().outcome, BookRemovalOutcome::Ready);
  card.events.clear();
  ASSERT_EQ(execute(BookRemovalAction::Remove).outcome, BookRemovalOutcome::Removed);
  const auto events = card.events.size();
  for (size_t cut = 0; cut < events; ++cut) {
    SCOPED_TRACE(cut);
    card = initial;
    card.disk = card.files;
    nonce = 0;
    request.operation = 1;
    request.action = BookRemovalAction::Preview;
    BookRemoval attempt;
    auto ready = attempt.previewRemoval(request, scope, "/book.epub");
    ASSERT_EQ(ready.outcome, BookRemovalOutcome::Ready);
    request.token = ready.token;
    ++request.operation;
    request.action = BookRemovalAction::Remove;
    card.events.clear();
    card.stop = int(cut);
    try {
      attempt.execute(request, scope);
    } catch (const PowerCut&) {
    }
    card.restart();
    BookRemoval recovered;
    ++request.foreground;
    ++request.operation;
    auto result = recovered.previewRemoval(request, scope, "/book.epub");
    ASSERT_TRUE(result.outcome == BookRemovalOutcome::Ready || result.outcome == BookRemovalOutcome::Removed)
        << int(result.outcome);
    if (result.outcome == BookRemovalOutcome::Removed) {
      request.token = result.token;
      request.action = BookRemovalAction::Undo;
      ++request.operation;
      ASSERT_EQ(recovered.execute(request, scope).outcome, BookRemovalOutcome::Undone);
    }
    EXPECT_EQ(card.files.at("/book.epub"), "book bytes");
    sidecars();
  }
}
}  // namespace
