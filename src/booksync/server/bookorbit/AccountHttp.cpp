// SPDX-License-Identifier: GPL-3.0-or-later
#include <KOReaderCredentialStore.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>
#include <string>

#include "../../../../lib/hal/HalHttp.h"
#include "AccountPassword.h"
#include "LiveAdapter.h"
#include "NativeTrust.h"
#include "booksync/system/NetworkPhase.h"
namespace booksync::server {
namespace {
bool accountHttpPermitted() { return networkAdmission().permitted(); }
class DeviceAccountHttp final : public AccountHttp {
  bool resourceFailure_ = false;

 public:
  bool resourceFailure() const override { return resourceFailure_; }
  int exchange(std::string_view origin, const char* path, const AccountBody* body, std::string_view bearer,
               char* response, size_t capacity, size_t& bytes, SignInPermit permit) override {
    bytes = 0;
    resourceFailure_ = false;
    if (!permit.permitted() || origin.empty() || origin.size() > 512 ||
        origin.find_first_of("\r\n?#@\\") != origin.npos || origin.find('\0') != origin.npos)
      return 0;
    std::string url(origin);
    if (url.find("://") == url.npos) url.insert(0, "https://");
    const auto scheme = url.find("://");
    for (size_t i = 0; i < scheme; ++i)
      if (url[i] >= 'A' && url[i] <= 'Z') url[i] += 'a' - 'A';
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) return 0;
    while (!url.empty() && url.back() == '/') url.pop_back();
    constexpr std::string_view sync = "/api/v1/koreader";
    if (url.size() >= sync.size() && url.compare(url.size() - sync.size(), sync.size(), sync) == 0)
      url.resize(url.size() - sync.size());
    else if (url.size() >= 7 && url.compare(url.size() - 7, 7, "/api/v1") == 0)
      url.resize(url.size() - 7);
    url += "/api/v1";
    url += path;
    NativeTrust trust;
    if (!trust.prepare(url, accountHttpPermitted)) return 0;
    const auto memory = memorySnapshot();
    if (!networkAdmission().permitted() || memory.internalFree < Admission::minimumFree ||
        memory.internalLargest < Admission::minimumLargest) {
      resourceFailure_ = true;
      return 0;
    }
    HalHttp client;
    const std::string authorization = bearer.empty() ? std::string{} : std::string("Bearer ") + std::string(bearer);
    HalHttpHeader headers[3]{{"Accept", "application/json"}};
    size_t count = 1;
    if (!authorization.empty()) headers[count++] = {"Authorization", authorization};
    if (body) headers[count++] = {"Content-Type", "application/json"};
    const auto read = [](void* context, size_t offset, uint8_t* data, size_t size) {
      return static_cast<const AccountBody*>(context)->read(offset, data, size);
    };
    const auto allowed = [](void* context) {
      return static_cast<SignInPermit*>(context)->permitted() && networkAdmission().permitted();
    };
    const int status = client.exchangeMemory(
        url, body ? "POST" : "GET", headers, count, response, capacity, bytes, trust.selectedRoots(),
        body ? HalHttpUpload{body->size(), read, const_cast<AccountBody*>(body)} : HalHttpUpload{}, allowed, &permit);
    resourceFailure_ = client.resourceFailure();
    return status;
  }
};
class DeviceAccountSessionStore final : public AccountSessionStore {
 public:
  const AccountSession* currentSession() const override { return KOREADER_STORE.getAccountSession(); }
  bool checkpoint(std::unique_ptr<AccountSession>& value) override {
    return KOREADER_STORE.commitAccountSession(value);
  }
};
}  // namespace
AccountHttp& deviceAccountHttp() {
  static DeviceAccountHttp http;
  return http;
}
AccountSessionStore& deviceAccountSessionStore() {
  static DeviceAccountSessionStore store;
  return store;
}
}  // namespace booksync::server

namespace booksync::server {
AccountSignInAdapter* LiveAdapter::accountSignInAdapter(Account& authority) {
  if (!accountPassword_) {
    // One small device-lifetime controller. Request/session workspaces are cold
    // fallible allocations owned only by the serialized auth job/store.
    accountPassword_ =
        makeUniqueNoThrow<AccountPassword>(authority, deviceAccountHttp(), deviceAccountSessionStore(), nextOwner_);
    if (!accountPassword_) LOG_ERR("BSA", "Account adapter allocation failed");
  }
  return accountPassword_.get();
}
bool LiveAdapter::revokeAccount() {
  auto& store = deviceAccountSessionStore();
  if (!store.currentSession()) return true;
  std::unique_ptr<AccountSession> empty;
  return store.checkpoint(empty);
}
}  // namespace booksync::server
