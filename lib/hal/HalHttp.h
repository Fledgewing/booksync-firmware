// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <SecureHttpClient.h>

#include <memory>
#include <string>
#include <string_view>

struct HalHttpHeader {
  std::string_view name, value;
};
struct HalHttpOptions {
  uint8_t redirects = 0;
  void* context = nullptr;
  bool (*progress)(void*, size_t bytes) = nullptr;
};
struct HalHttpUpload {
  size_t size = 0;
  size_t (*read)(void*, size_t offset, uint8_t*, size_t capacity) = nullptr;
  void* context = nullptr;
};
// Generic bounded response cursor. Caller serializes the spool and supplies an
// atomic cancellation predicate; no application/account policy enters the HAL.
// Physical builds compile SDK streaming in the HAL translation unit; native
// profiles retain the same inline body when replacing the board HAL library.
class HalHttp final {
 public:
  using Permitted = bool (*)();
  ~HalHttp() { reset(); }
  int open(const std::string& url, const char* method, std::string_view payload, const HalHttpHeader* headers,
           size_t count, const char* spool, size_t maximum, Permitted permitted, const char* trustedRoots,
           HalHttpUpload upload = {}, HalHttpOptions options = {});
  bool requestStarted() const { return requestStarted_; }
  int read(char* out, size_t size) {
    if (!complete_ || !body_ || !permitted_ || !permitted_()) return -1;
    const auto bytes = body_.read(out, size);
    if (bytes > 0) read_ += bytes;
    return bytes;
  }
  int finish() const { return complete_ && body_ && read_ == size_ ? status_ : 0; }
  void close() {
    body_.close();
    if (http_) {
      http_->end();
      http_->begin("");
    }
    complete_ = false;
    status_ = 0;
    read_ = size_ = 0;
    permitted_ = nullptr;
  }
  void reset() {
    close();
    http_.reset();
  }

 private:
  std::unique_ptr<freeink::SecureHttpClient> http_;
  FsFile body_;
  Permitted permitted_ = nullptr;
  int status_ = 0;
  bool complete_ = false, requestStarted_ = false;
  size_t read_ = 0, size_ = 0;
};

#if !defined(HAL_HTTP_OUT_OF_LINE) && (defined(SIMULATOR) || !defined(ARDUINO))
#define HAL_HTTP_BODY_ATTR inline
#include "HalHttpOpen.h"
#endif
