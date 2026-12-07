// SPDX-License-Identifier: GPL-3.0-or-later
#include <GzipStream.h>

#include "../../../../lib/hal/HalHttp.h"
#include "LiveAdapter.h"
#include "NativeTrust.h"
#include "TransportTrust.h"
#include "booksync/system/NetworkPhase.h"

namespace booksync::server {
namespace {
bool permitted() { return networkAdmission().permitted(); }
class DeviceHttp final : public HttpPort {
  // The borrower is destroyed before its retained trust snapshot.
  NativeTrust trust_;
  HalHttp http_;
  CopyWorkspace<GzipStream> gzip_;
  bool started_ = false, binary_ = false, resourceFailure_ = false, gzipResponse_ = false;

 public:
  bool canceled() const override { return !networkAdmission().permitted(); }
  int open(const HttpLogin& login, const char* method, std::string_view path, std::string_view payload,
           size_t maximum) override {
    return request(login, method, path, payload, maximum, {});
  }
  int openStream(const HttpLogin& login, const char* method, std::string_view path, HttpBody body,
                 size_t maximum) override {
    if (!body.size || !body.read || body.size > Catalog::MaxPageBytes) {
      close();
      return 0;
    }
    return request(login, method, path, {}, maximum, {body.size, body.read, body.context});
  }

  int openHealth(const HttpLogin& login) override {
    return request(login, "GET", "/health", {}, 4096, {}, false, true);
  }
  int responseStatus() const override { return http_.responseStatus(); }
  bool htmlResponse() const override { return http_.htmlResponse(); }
  bool hostnameMismatch() const override { return http_.hostnameMismatch(); }

  int openBinary(const HttpLogin& login, std::string_view path, size_t maximum) override {
    return request(login, "GET", path, {}, maximum, {}, true);
  }

 private:
  int request(const HttpLogin& login, const char* method, std::string_view path, std::string_view payload,
              size_t maximum, HalHttpUpload upload, bool binary = false, bool health = false) {
    close();
    started_ = false;
    resourceFailure_ = false;
    if (!permitted() || !maximum || maximum > (binary ? 512ull * 1024 * 1024 : Catalog::MaxPageBytes) || path.empty() ||
        path.front() != '/' || path.find_first_of(std::string_view("\r\n\0", 3)) != path.npos)
      return 0;
    // Evidence/cursor allocations may have followed initial phase admission.
    const auto memory = memorySnapshot();
    if (memory.internalFree < Admission::minimumFree || memory.internalLargest < Admission::minimumLargest) {
      resourceFailure_ = true;
      LOG_ERR("BSH", "Sync deferred: internal memory below admission floor");
      return 0;
    }
    std::string url(login.origin.data());
    if (url.find("://") == url.npos) url.insert(0, "https://");
    const auto schemeEnd = url.find("://");
    for (size_t i = 0; i < schemeEnd; ++i)
      if (url[i] >= 'A' && url[i] <= 'Z') url[i] += 'a' - 'A';
    while (!url.empty() && url.back() == '/') url.pop_back();
    if (url.find_first_of("?#@") != url.npos) return 0;
    constexpr std::string_view suffix = "/api/v1/koreader";
    if (url.size() >= suffix.size() && url.compare(url.size() - suffix.size(), suffix.size(), suffix) == 0)
      url.resize(url.size() - suffix.size());
    else if (url.size() >= 7 && url.compare(url.size() - 7, 7, "/api/v1") == 0)
      url.resize(url.size() - 7);
    url += "/api/v1";
    url.append(path.data(), path.size());
    if (!health && login.authorizationUser[0] && url.rfind("https://", 0) != 0) return 0;
    if (!trust_.prepare(url, permitted)) return 0;
    // A retained certificate is a bounded worker allocation. Recheck after it
    // is loaded rather than spending the admission floor on the TLS handshake.
    const auto ready = memorySnapshot();
    if (ready.internalFree < Admission::minimumFree || ready.internalLargest < Admission::minimumLargest) {
      trust_.reset();
      resourceFailure_ = true;
      LOG_ERR("BSH", "Sync deferred: trust workspace below admission floor");
      return 0;
    }
    const bool catalogGet = !binary && !health && !strcmp(method, "GET") && payload.empty() && !upload.read &&
                            path.starts_with("/koreader/plugin/catalog/");
    bool acceptGzip = false;
#if FREEINK_FB_PSRAM
    // A full dictionary/state exceeds C3 headroom. Pro's optional transport
    // codec is strictly PSRAM-owned and reused across pages, never a second DOM.
    if (catalogGet) {
      if (!gzip_) gzip_.init();
      acceptGzip = bool(gzip_);
      if (!acceptGzip) LOG_ERR("BSH", "Gzip workspace unavailable; requesting identity");
    }
#endif
    // Six borrowed header pairs (~192 bytes on host) avoid a second heap-backed
    // header list; the HAL's SDK copies them only for this bounded request.
    HalHttpHeader headers[6]{
        {"Accept", "application/json"}, {"x-auth-user", login.user.data()}, {"x-auth-key", login.secret.data()}};
    size_t count = health ? 1 : 3;
    if (!health && login.authorizationUser[0]) {
      headers[count++] = {"CF-Access-Client-Id", login.authorizationUser.data()};
      headers[count++] = {"CF-Access-Client-Secret", login.authorizationSecret.data()};
    }
    if (catalogGet) headers[count++] = {"Accept-Encoding", acceptGzip ? "gzip" : "identity"};
    if (!payload.empty() || upload.read) headers[count++] = {"Content-Type", "application/json"};
    binary_ = binary || health;
    // A direct path can expire before DERP takes over. Body idle allows that
    // bounded fallback and TCP retransmission; TCP/header policy is unchanged.
    const auto status = http_.open(url, method, payload, headers, count, "/.booksync/http.body.tmp", maximum, permitted,
                                   trust_.selectedRoots(), upload,
                                   {0, nullptr, nullptr, health,
                                    static_cast<uint16_t>(path == "/koreader/plugin/catalog/dashboard" ? 45000 : 15000),
                                    45000, catalogGet, catalogGet});
    started_ = http_.requestStarted();
    // A handshake can succeed before the response fails under fragmentation.
    // Sample before teardown releases TLS buffers and hides that evidence.
    resourceFailure_ = http_.resourceFailure();
    if (status <= 0) {
      const auto after = memorySnapshot();
      resourceFailure_ = resourceFailure_ || after.internalFree < Admission::minimumFree ||
                         after.internalLargest < Admission::minimumLargest;
    }
    if (status == 200 && catalogGet) {
      const auto encoding = http_.encoding();
      if (encoding == HalHttpEncoding::Unsupported || (encoding == HalHttpEncoding::Gzip && !acceptGzip)) {
        LOG_ERR("BSH", "Unsupported catalog content encoding");
        http_.close();
        return 0;
      }
      if (encoding == HalHttpEncoding::Gzip) {
        gzipResponse_ = gzip_->begin(
            [](void* raw, uint8_t* out, size_t capacity) {
              return static_cast<DeviceHttp*>(raw)->http_.read(reinterpret_cast<char*>(out), capacity);
            },
            [](void*) { return permitted(); }, this, maximum);
        if (!gzipResponse_) {
          LOG_ERR("BSH", "Invalid compressed catalog header");
          http_.close();
          return 0;
        }
      }
    }
    return status;
  }

 public:
  bool requestStarted() const override { return started_; }
  bool resourceFailure() const override { return resourceFailure_; }
  int read(char* out, size_t size) override {
    return gzipResponse_ ? gzip_->read(reinterpret_cast<uint8_t*>(out), size) : http_.read(out, size);
  }
  int finish() override { return !permitted() || (gzipResponse_ && !gzip_->complete()) ? 0 : http_.finish(); }
  void close() override {
    http_.close();
    gzipResponse_ = false;
    if (binary_ && Storage.exists("/.booksync/http.body.tmp") && !Storage.remove("/.booksync/http.body.tmp"))
      LOG_ERR("BSD", "Disposable HTTP spool cleanup deferred");
    binary_ = false;
    trust_.reset();
  }
  void release() override {
    close();
    http_.reset();
    gzip_.reset();
    trust_.reset();
  }
};
}  // namespace
HttpPort& deviceHttpPort() {
  static DeviceHttp port;
  return port;
}
}  // namespace booksync::server
