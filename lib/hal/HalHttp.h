// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <SecureHttpClient.h>

#include <cstring>
#include <memory>
#include <string>
#include <string_view>

#include "HalHttpEncoding.h"

struct HalHttpHeader {
  std::string_view name, value;
};
struct HalHttpOptions {
  uint8_t redirects = 0;
  void* context = nullptr;
  bool (*progress)(void*, size_t bytes) = nullptr;
  bool captureEvidence = false;
  uint16_t timeoutMs = 15000;
  uint16_t bodyIdleMs = 0;       // Zero inherits connection/header timeout.
  bool captureEncoding = false;  // Retain only a fixed encoding enum.
  bool reuse = false;            // Caller retains immutable trust/ownership until close().
};
struct HalHttpUpload {
  size_t size = 0;
  size_t (*read)(void*, size_t offset, uint8_t*, size_t capacity) = nullptr;
  void* context = nullptr;
};
// Generic bounded response cursor. Caller serializes the spool and supplies an
// atomic cancellation predicate; no application/account policy enters the HAL.
// Header-only so native simulator profiles can reuse it while replacing the
// board-specific HAL library. The sole production caller owns one instance.
class HalHttp final {
 public:
  using Permitted = bool (*)();
  ~HalHttp() { reset(); }
  int open(const std::string& url, const char* method, std::string_view payload, const HalHttpHeader* headers,
           size_t count, const char* spool, size_t maximum, Permitted permitted, const char* trustedRoots,
           HalHttpUpload upload = {}, HalHttpOptions options = {});
  // Small sensitive replies stay in caller-owned RAM. No response spool is
  // created; both data and cancellation contexts are borrowed until return.
  int exchangeMemory(const std::string& url, const char* method, const HalHttpHeader* headers, size_t count,
                     char* output, size_t capacity, size_t& bytes, const char* roots, HalHttpUpload upload,
                     bool (*allowed)(void*), void* context) {
    close();
    bytes = 0;
    const auto permitted = [&] { return allowed && allowed(context); };
    if (!permitted() || !output || !capacity || count > 8 || (url.rfind("https://", 0) == 0 && (!roots || !*roots)))
      return 0;
    if (!http_) {
      static_assert(sizeof(freeink::SecureHttpClient) <= 2048);
      http_ = makeUniqueNoThrow<freeink::SecureHttpClient>();
      if (!http_) {
        LOG_ERR("HTTP", "Memory response transport allocation failed");
        return 0;
      }
    }
    if (!http_->begin(url)) return 0;
    http_->setCACert(roots);
    http_->setTimeout(15000);
#if defined(FREEINK_NET_BODY_IDLE_TIMEOUT) && FREEINK_NET_BODY_IDLE_TIMEOUT
    http_->setBodyIdleTimeout(0);
#endif
    http_->setFollowRedirects(0);
    http_->setReuse(false);
    http_->setUserAgent("BookSync");
    for (size_t i = 0; i < count; ++i) http_->addHeader(std::string(headers[i].name), std::string(headers[i].value));
    const auto receive = [&](const uint8_t* data, size_t size) {
      if (!permitted() || size > capacity - bytes) return false;
      std::memcpy(output + bytes, data, size);
      bytes += size;
      return true;
    };
    const auto abort = [&] { return !permitted(); };
    const int status = upload.read
                           ? http_->sendRequestStream(method, upload.size, upload.read, upload.context, receive, abort)
                           : http_->sendRequest(method, nullptr, 0, receive, abort);
    const bool complete = http_->responseComplete() && !http_->aborted() && !http_->callbackAborted() && permitted();
    http_->end();
    http_->begin("");
    return complete ? status : 0;
  }
  HalHttpEncoding encoding() const { return encoding_; }
  bool resourceFailure() const { return resourceFailure_; }
  bool requestStarted() const { return requestStarted_; }
  int responseStatus() const { return responseStatus_; }
  bool htmlResponse() const { return htmlResponse_; }
  bool hostnameMismatch() const { return hostnameMismatch_; }
  int read(char* out, size_t size) {
    if (!complete_ || !body_ || !permitted_ || !permitted_()) return -1;
    const auto bytes = body_.read(out, size);
    if (bytes > 0) read_ += bytes;
    return bytes;
  }
  int finish() const { return complete_ && body_ && read_ == size_ ? status_ : 0; }
  // Keep only an entirely consumed, successful response. Explicit close/reset
  // always tears down TLS before its borrowed trust owner can be released.
  bool closeResponse() {
    if (reusable_ && !complete_ && !body_) return true;
    const bool keep =
        reusable_ && complete_ && status_ >= 200 && status_ < 300 && read_ == size_ && permitted_ && permitted_();
    const bool closed = body_.close();
    if (!closed) LOG_ERR("HTTP", "Response cursor close failed");
    if (!keep || !closed) {
      close();
      return false;
    }
    http_->begin("");  // Clear copied private request headers, retain clean socket.
    complete_ = false;
    status_ = 0;
    read_ = size_ = 0;
    permitted_ = nullptr;
    return true;
  }
  void disconnect() {
    reusable_ = false;
    retainedRoots_ = nullptr;
    retainedPermit_ = nullptr;
    if (http_) {
      http_->end();
      http_->begin("");
    }
  }
  void close() {
    disconnect();
    body_.close();
    complete_ = false;
    status_ = 0;
    read_ = size_ = 0;
    permitted_ = nullptr;
    responseStatus_ = 0;
    encoding_ = HalHttpEncoding::Identity;
    htmlResponse_ = hostnameMismatch_ = false;
  }
  void reset() {
    close();
    http_.reset();
  }

 private:
  std::unique_ptr<freeink::SecureHttpClient> http_;
  FsFile body_;
  Permitted permitted_ = nullptr;
  int status_ = 0, responseStatus_ = 0;
  HalHttpEncoding encoding_ = HalHttpEncoding::Identity;
  bool htmlResponse_ = false, hostnameMismatch_ = false;
  const char* retainedRoots_ = nullptr;
  Permitted retainedPermit_ = nullptr;
  bool reusable_ = false;
  bool complete_ = false, requestStarted_ = false, resourceFailure_ = false;
  size_t read_ = 0, size_ = 0;
};

#if !defined(HAL_HTTP_OUT_OF_LINE) && (defined(SIMULATOR) || !defined(ARDUINO))
#define HAL_HTTP_BODY_ATTR inline
#include "HalHttpOpen.h"
#endif
