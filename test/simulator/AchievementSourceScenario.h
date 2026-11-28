// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "booksync/server/bookorbit/LiveAdapter.h"
#include "booksync/services/Account.h"
namespace achievementSourceScenario {
using namespace booksync;
inline void require(bool okay) {
  if (!okay) {
    LOG_ERR("BSAW", "Saved award source scenario failed");
    std::fflush(nullptr);
    std::_Exit(21);
  }
}
struct FixtureHttp final : server::HttpPort {
  std::string_view dashboard = R"({"achievements":{"earned":3,"total":12}})";
  std::string_view reply{};
  size_t offset = 0;
  unsigned calls = 0;
  int open(const server::HttpLogin&, const char*, std::string_view path, std::string_view, size_t maximum) override {
    ++calls;
    require(maximum > 0);
    reply = path == "/koreader/plugin/catalog/dashboard" ? dashboard : R"({"items":[],"hasMore":false,"total":0})";
    offset = 0;
    return 200;
  }
  int read(char* data, size_t capacity) override {
    const auto n = std::min(capacity, std::min(size_t(3), reply.size() - offset));
    if (n) std::memcpy(data, reply.data() + offset, n);
    offset += n;
    return static_cast<int>(n);
  }
  int finish() override { return 200; }
  void close() override {}
};
inline void run() {
  if (!std::getenv("BOOKSYNC_ACHIEVEMENT_SOURCE_PROBE")) return;
  struct Fixture {
    FixtureHttp http;
    server::LiveAdapter adapter{http}, restored{http};
    Account account{adapter}, other{adapter}, restoredAccount{restored};
    CredentialCapture capture;
    AchievementSummary value;
    uint64_t revision = 0;
    bool stale = false;
  };
  static Fixture f;
  auto restore = [&](Account& account, const char* user) {
    char key[] = "0123456789abcdef0123456789abcdef";
    require(f.capture.capture(LoginKind::Sync, "synthetic-origin", user, key, 32, true));
    require(account.restoreLogin(f.capture, account.snapshot().ticket) == AuthError::None);
  };
  restore(f.account, "award-account");
  restore(f.other, "separate-account");
  const auto owner = f.account.snapshot().syncOwner;
  require(f.adapter.requestAchievementSummary(owner));
  require(f.http.calls == 0);
  require(f.adapter.cachedAchievementSummary(owner, f.value, f.revision, f.stale) &&
          f.value.availability == AchievementAvailability::NotSaved);
  auto refresh = [&]() {
    require(f.adapter.selectSyncSession(owner));
    require(f.adapter.startCatalog("synthetic-device"));
    f.adapter.endSyncSession();
    require(f.adapter.cachedAchievementSummary(owner, f.value, f.revision, f.stale));
  };
  refresh();
  require(f.value.availability == AchievementAvailability::Ready && f.value.earned == 3 && f.value.total == 12 &&
          !f.stale);
  require(!f.adapter.cachedAchievementSummary(f.other.snapshot().syncOwner, f.value, f.revision, f.stale));
  require(f.value.earned == 0);
  restore(f.restoredAccount, "award-account");
  const auto before = f.http.calls;
  const auto restoredOwner = f.restoredAccount.snapshot().syncOwner;
  require(f.restored.requestAchievementSummary(restoredOwner));
  require(f.restored.cachedAchievementSummary(restoredOwner, f.value, f.revision, f.stale) && f.value.earned == 3);
  require(f.http.calls == before);
  f.http.dashboard = R"({"achievements":{"earned":0,"total":12}})";
  refresh();
  require(f.value.availability == AchievementAvailability::Ready && f.value.earned == 0 && f.value.total == 12);
  f.http.dashboard = "{}";
  refresh();
  require(f.value.availability == AchievementAvailability::Unsupported);
  f.http.dashboard = R"({"achievements":null})";
  refresh();
  require(f.value.availability == AchievementAvailability::Off);
  f.http.dashboard = R"({"achievements":{"earned":99,"total":12}})";
  refresh();
  require(f.value.availability == AchievementAvailability::Off && f.stale);
  LOG_INF("BSAW", "BookSync saved achievement source PASS: seven native cache/session cases");
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace achievementSourceScenario
