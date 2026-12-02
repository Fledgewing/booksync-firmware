#include <cassert>
#include <type_traits>

#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/ui/Home.h"

// Pure UI translation unit is compiled independently with public headers only.
bool paintOffline(const booksync::Library& library);

namespace {
unsigned noticeCheckpoints = 0;
bool failNoticeCheckpoint() {
  ++noticeCheckpoints;
  booksync::publishUpgradeState(true, false, failNoticeCheckpoint);
  return false;
}
class FakeLibrary final : public booksync::Library {
 public:
  mutable unsigned paints = 0;
  unsigned commands = 0;
  booksync::Capabilities capabilities() const override { return {}; }
  booksync::Snapshot snapshot() const override {
    ++paints;
    booksync::Snapshot value;
    value.canOpenLastBook = true;
    return value;
  }
  booksync::CommandStatus submit(booksync::Intent intent) override {
    assert(intent == booksync::Intent::OpenLastBook);
    ++commands;
    return booksync::CommandStatus::Accepted;
  }
};
}  // namespace

int main() {
  using namespace booksync;
  static_assert(!std::is_default_constructible_v<SyncWriterToken>);
  static_assert(!std::is_copy_constructible_v<SyncWriterToken>);
  static_assert(!std::is_move_constructible_v<SyncWriterToken>);
  static_assert(sizeof(Snapshot) <= 16);
  auto& library = offlineLibrary();
  AccountView account;
  account.ticket = {9, 6};
  account.service = 7;
  account.available = true;
  account.syncReady = true;
  account.serviceLabel.fill('S');
  publishAccountView(account);
  assert(library.accountView().serviceLabel.back() == 0);
  assert(library.accountView().syncReady && !library.accountView().signedIn);
  assert(library.selectService({{9, 5}, 7}) == CommandStatus::Unavailable);
  assert(library.selectService({{9, 6}, 8}) == CommandStatus::Unsupported);
  assert(library.selectService({{9, 6}, 7}) == CommandStatus::Accepted);
  assert(library.accountView().selectedService == 7);
  assert(library.selectService({{9, 6}, 0}) == CommandStatus::Accepted);
  assert(library.accountView().selectedService == 0 && library.accountView().syncReady);
  account.available = false;
  publishAccountView(account);
  assert(library.selectService({{9, 6}, 7}) == CommandStatus::Unsupported);
  DownloadChoices downloadChoices;
  library.readDownloadChoices({}, downloadChoices);
  assert(downloadChoices.availability != Availability::Ready);
  assert(library.connectForDownload({}) == CommandStatus::Unavailable);
  assert(library.download({}, 0) == CommandStatus::Unavailable);
  assert(!library.bookDownloadStatus({}).id);
  assert(!library.downloadStatus(1).id);
  assert(library.resumeDownload(1) == CommandStatus::Unavailable);
  assert(library.cancelDownload(1) == CommandStatus::Unavailable);
  FakeLibrary fake;
  Home projected(fake);
  for (int paint = 0; paint < 4; ++paint) assert(projected.snapshot().canOpenLastBook);
  assert(fake.paints == 4 && fake.commands == 0);
  assert(projected.submit() == CommandStatus::Accepted);
  assert(fake.commands == 1);
  Home home(library);
  publishHomeBook(false);
  assert(!home.snapshot().canOpenLastBook);
  assert(home.submit() == CommandStatus::Unavailable);
  assert(!takeHomeOpenRequest());
  publishHomeBook(true);
  assert(home.snapshot().canOpenLastBook);
  assert(home.submit() == CommandStatus::Accepted);
  assert(takeHomeOpenRequest());
  assert(!takeHomeOpenRequest());
  // A retired Home cannot leave a navigation request for the next lifetime.
  home.submit();
  publishHomeBook(false);
  assert(!takeHomeOpenRequest());
  assert(library.submit(Intent::ResumeSavedReading) == CommandStatus::Accepted);
  publishHomeBook(true);
  resumeSavedReadingAfterHomeEntry();
  assert(takeHomeOpenRequest());
  assert(!takeHomeOpenRequest());
  resumeSavedReadingAfterHomeEntry();
  assert(!takeHomeOpenRequest());
  assert(library.submit(Intent::ResumeSavedReading) == CommandStatus::Accepted);
  publishHomeBook(false);
  resumeSavedReadingAfterHomeEntry();
  assert(!takeHomeOpenRequest());
  publishHomeBook(true);
  resumeSavedReadingAfterHomeEntry();
  assert(!takeHomeOpenRequest());
  for (int boot = 0; boot < 2; ++boot) {
    assert(paintOffline(library));
    assert(library.submit(Intent::Refresh) == CommandStatus::Unavailable);
    assert(library.submit(Intent::Sync) == CommandStatus::Unavailable);
    assert(library.snapshot().generation == 0);
    // Capability presence is independent of saved credentials/connectivity.
    // Advertising configured ports must perform no work during either boot.
    assert(defaultServerAdapter().capabilities().delivery);
    assert(defaultServerAdapter().capabilities().bookStatus);
  }
  publishUpgradeState(true, false, failNoticeCheckpoint);
  UpgradeNotice firstNotice(library);
  assert(firstNotice.pollNotice(true));
  firstNotice.back();
  assert(!library.snapshot().upgradeNoticePending);
  workLocalLibrary();  // A failed checkpoint republishes durable pending state.
  assert(noticeCheckpoints == 1);
  UpgradeNotice laterHome(library);
  assert(!laterHome.pollNotice(true));

  // Authentication problems are visible even before a first catalog exists,
  // but a late result cannot donate a problem to a different login epoch.
  account.available = true;
  account.selectedService = account.service;
  publishAccountView(account);
  publishSyncProblem({9, 5}, true);
  assert(!library.catalogSummary().signInRequired);
  publishSyncProblem(account.ticket, true);
  assert(library.catalogSummary().signInRequired);
  const auto previous = account.ticket;
  ++account.ticket.epoch;
  publishAccountView(account);
  assert(!library.catalogSummary().signInRequired);
  publishSyncProblem(previous, true);
  assert(!library.catalogSummary().signInRequired);
  publishSyncProblem(account.ticket, true);
  assert(library.catalogSummary().signInRequired);
  publishSyncProblem(account.ticket, false);
  assert(!library.catalogSummary().signInRequired);
}
