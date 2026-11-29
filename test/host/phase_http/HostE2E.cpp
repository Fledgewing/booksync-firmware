// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only real-network port. Production HAL/SDK framing has its separate host
// fault suite and all three native profiles; this runner exercises typed phase
// operations and the sole worker against the existing isolated E2E server.
#include <curl/curl.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "../../simulator/PhaseHttpScenario.h"
namespace booksync {
MemorySnapshot memorySnapshot() { return {1024 * 1024, 1024 * 1024, 0}; }
void reportMemory(const char*, size_t) {}
Admission& networkAdmission() {
  static Admission admission({nullptr, [](void*) { return memorySnapshot(); }, [](void*) { return true; },
                              [](void*) { return true; }, [](void*) { return true; }},
                             false);
  return admission;
}
}  // namespace booksync
namespace booksync::server {
namespace {
class HostHttp final : public HttpPort {
  std::string response_;
  size_t at_ = 0, maximum_ = 0;
  int status_ = 0;
  static size_t receive(char* data, size_t unit, size_t count, void* raw) {
    auto& self = *static_cast<HostHttp*>(raw);
    const size_t size = unit * count;
    if (!networkAdmission().permitted() || size > self.maximum_ - self.response_.size()) return 0;
    self.response_.append(data, size);
    return size;
  }

 public:
  int open(const HttpLogin& login, const char* method, std::string_view path, std::string_view payload,
           size_t maximum) override {
    close();
    if (!networkAdmission().permitted() || !maximum || maximum > Catalog::MaxPageBytes || path.empty() ||
        path.front() != '/')
      return 0;
    maximum_ = maximum;
    std::string url = login.origin.data();
    while (!url.empty() && url.back() == '/') url.pop_back();
    url += "/api/v1";
    url.append(path);
    CURL* client = curl_easy_init();
    if (!client) return 0;
    curl_slist* headers = nullptr;
    const std::string user = std::string("x-auth-user: ") + login.user.data(),
                      secret = std::string("x-auth-key: ") + login.secret.data();
    headers = curl_slist_append(headers, user.c_str());
    headers = curl_slist_append(headers, secret.c_str());
    headers = curl_slist_append(headers, "Accept: application/json");
    headers = curl_slist_append(headers, "Content-Type: application/json");
    curl_easy_setopt(client, CURLOPT_URL, url.c_str());
    curl_easy_setopt(client, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(client, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(client, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(client, CURLOPT_TIMEOUT_MS, 15000L);
    curl_easy_setopt(client, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(client, CURLOPT_NOPROXY, "*");
    curl_easy_setopt(client, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(client, CURLOPT_WRITEDATA, this);
    if (!payload.empty()) {
      curl_easy_setopt(client, CURLOPT_POSTFIELDS, payload.data());
      curl_easy_setopt(client, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(payload.size()));
    }
    const auto result = curl_easy_perform(client);
    long code = 0;
    curl_easy_getinfo(client, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(client);
    curl_slist_free_all(headers);
    status_ = result == CURLE_OK ? static_cast<int>(code) : 0;
    return status_;
  }
  int openStream(const HttpLogin& login, const char* method, std::string_view path, HttpBody body,
                 size_t maximum) override {
    // Host-only socket runner: this contiguous test buffer is not compiled into
    // firmware. Device/simulator scenarios use the production streamed HAL.
    std::string payload;
    payload.reserve(body.size);
    std::array<uint8_t, 256> chunk{};
    for (size_t at = 0; at < body.size;) {
      const size_t size = std::min(chunk.size(), body.size - at);
      if (!body.read || body.read(body.context, at, chunk.data(), size) != size) return 0;
      payload.append(reinterpret_cast<char*>(chunk.data()), size);
      at += size;
    }
    return open(login, method, path, payload, maximum);
  }
  int read(char* out, size_t size) override {
    if (!status_ || !networkAdmission().permitted()) return -1;
    size = std::min(size, response_.size() - at_);
    std::memcpy(out, response_.data() + at_, size);
    at_ += size;
    return static_cast<int>(size);
  }
  int finish() override { return at_ == response_.size() ? status_ : 0; }
  void close() override {
    response_.clear();
    at_ = 0;
    status_ = 0;
  }
};
}  // namespace
HttpPort& deviceHttpPort() {
  static HostHttp port;
  return port;
}
}  // namespace booksync::server
int main() {
  if (!std::getenv("BOOKSYNC_PHASE_HTTP_SCENARIO")) return 2;
  if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return 2;
  phase_http_scenario::run();
  return 2;
}
