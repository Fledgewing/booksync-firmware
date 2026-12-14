// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "HalHttp.h"
#include "HalTransferMetrics.h"

HAL_HTTP_BODY_ATTR int HalHttp::open(const std::string& url, const char* method, std::string_view payload,
                                     const HalHttpHeader* headers, size_t count, const char* spool, size_t maximum,
                                     Permitted permitted, const char* trustedRoots, HalHttpUpload upload,
                                     HalHttpOptions options) {
  if (!options.reuse || retainedRoots_ != trustedRoots || retainedPermit_ != permitted || !closeResponse()) close();
  retainedRoots_ = trustedRoots;
  retainedPermit_ = permitted;
  struct Failure {
    HalHttp& self;
    bool done = false;
    ~Failure() {
      if (!done) self.disconnect();
    }
  } failure{*this};
  requestStarted_ = false;
  resourceFailure_ = false;
  responseStatus_ = 0;
  htmlResponse_ = hostnameMismatch_ = false;
  if (!permitted || !permitted() || !spool || !maximum || maximum > 512ull * 1024 * 1024 || count > 8) return 0;
  if (upload.size > 4 * 1024 * 1024 || bool(upload.size) != bool(upload.read) || (upload.read && !payload.empty()))
    return 0;
  const bool secure = url.rfind("https://", 0) == 0;
  if ((!secure && url.rfind("http://", 0) != 0) || (secure && (!trustedRoots || !*trustedRoots))) {
    LOG_ERR("HTTP", "Verified transport trust unavailable");
    return 0;
  }
  if (!http_) {
    // <=2 KiB SDK control object, too large for the task stack. Reused for all
    // requests in this worker session; reset releases it before reading.
    static_assert(sizeof(freeink::SecureHttpClient) <= 2048);
    http_ = makeUniqueNoThrow<freeink::SecureHttpClient>();
    if (!http_) {
      resourceFailure_ = true;
      LOG_ERR("HTTP", "Cannot allocate bounded HTTP session");
      return 0;
    }
  }
  permitted_ = permitted;
  if (!http_->begin(url)) {
    LOG_ERR("HTTP", "Rejected request origin");
    return 0;
  }
  http_->setTimeout(options.timeoutMs);
#if defined(FREEINK_NET_BODY_IDLE_TIMEOUT) && FREEINK_NET_BODY_IDLE_TIMEOUT
  http_->setBodyIdleTimeout(options.bodyIdleMs);
#endif
  http_->setFollowRedirects(options.redirects <= 3 ? options.redirects : 3);
  http_->setAllowRedirectDowngrade(false);
  http_->setReuse(options.reuse);
  http_->setCACert(trustedRoots);
  http_->setUserAgent("BookSync");
  for (size_t i = 0; i < count; ++i) http_->addHeader(std::string(headers[i].name), std::string(headers[i].value));
  body_ = Storage.open(spool, O_WRONLY | O_CREAT | O_TRUNC);
  if (!body_) {
    LOG_ERR("HTTP", "Cannot create response spool");
    close();
    return 0;
  }
  size_t bytes = 0;
  bool written = true;
  hal_transfer_metrics::Call networkMetric(hal_transfer_metrics::Kind::Http);
  const auto receive = [&](const uint8_t* data, size_t size) {
    networkMetric.bytes(size);
    if (!permitted() || size > maximum - bytes) return false;
    if (body_.write(data, size) != size) {
      written = false;
      return false;
    }
    bytes += size;
    return !options.progress || options.progress(options.context, bytes);
  };
  const auto abort = [permitted] { return !permitted(); };
  const auto connectionsBefore = http_->transportConnections();
  const auto handshakesBefore = http_->tlsHandshakes();
  requestStarted_ = true;  // Conservative: the SDK may have sent bytes even on failure.
  const auto status = upload.read
                          ? http_->sendRequestStream(method, upload.size, upload.read, upload.context, receive, abort)
                          : http_->sendRequest(method, reinterpret_cast<const uint8_t*>(payload.data()), payload.size(),
                                               receive, abort);
  hal_transfer_metrics::connections(http_->transportConnections() - connectionsBefore,
                                    http_->tlsHandshakes() - handshakesBefore);
  networkMetric.finish();
  responseStatus_ = status;
  if (options.captureEvidence) {
    hostnameMismatch_ = http_->hostnameMismatch();
    // The SDK owns a bounded header map. Its value-copy getter is used only
    // for this cold health probe, never for catalog pages or binary transfers.
    auto type = http_->getHeader("content-type");
    for (char& c : type)
      if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    htmlResponse_ = type.find("text/html") != type.npos || type.find("application/xhtml+xml") != type.npos;
  }
  if (options.captureEncoding) encoding_ = halHttpEncoding(http_->getHeader("content-encoding"));
  resourceFailure_ = http_->resourceFailure();
  const bool canceled = http_->aborted() || !permitted();
  complete_ = written && http_->responseComplete() && !http_->callbackAborted() && !http_->aborted() && permitted();
  LOG_INF("HTTP", "Framing status=%d bytes=%u complete=%u aborted=%u callback=%u resource=%u", status, unsigned(bytes),
          unsigned(complete_), unsigned(http_->aborted()), unsigned(http_->callbackAborted()),
          unsigned(resourceFailure_));
  if (!body_.close()) {
    LOG_ERR("HTTP", "Response spool close failed");
    complete_ = false;
  }
  reusable_ = options.reuse && complete_ && !resourceFailure_ && status >= 200 && status < 300;
  if (!reusable_) {
    http_->end();
    http_->begin("");  // Release SDK-owned private header references.
  }
  status_ = complete_ ? status : 0;
  size_ = bytes;
  if (complete_) {
    body_ = Storage.open(spool, O_RDONLY);
    if (!body_) {
      LOG_ERR("HTTP", "Cannot reopen complete response spool");
      close();
    }
  } else {
    if (canceled)
      LOG_INF("HTTP", "Response canceled; no body cursor published");
    else
      LOG_ERR("HTTP", "Response incomplete; no body cursor published");
  }
  failure.done = complete_ && status_ >= 200 && status_ < 300;
  return status_;
}

#undef HAL_HTTP_BODY_ATTR
