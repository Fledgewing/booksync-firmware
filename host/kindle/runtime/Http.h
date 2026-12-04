// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wolfssl/ssl.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
namespace booksync::posix {
struct HttpOptions {
  std::string caFile, proxyHost;
  uint16_t proxyPort = 0;
  bool tailnetRequired = true;
  uint32_t timeoutMs = 30000;
};
struct HttpResponse {
  int status = 0;
  uint64_t length = 0;
  bool lengthKnown = false;
  std::string etag, range, location;
};
struct Url {
  std::string host, port, path, origin;
  static bool parse(std::string_view, Url&);
};
// One worker owns a client. cancel is shared with the IPC controller.
// Only HTTPS; caller-supplied header blocks stay within their initial origin.
class Http final {
 public:
  Http(const HttpOptions&, const std::atomic<bool>& cancel);
  ~Http();
  Http(const Http&) = delete;
  Http& operator=(const Http&) = delete;
  bool open(std::string_view url, std::string_view method, std::string_view headers, std::string_view body,
            HttpResponse&, unsigned redirects = 3);
  int read(void*, size_t);
  bool finish();
  void close();
  bool requestStarted() const { return requestStarted_; }

 private:
  HttpOptions options_;
  const std::atomic<bool>& cancel_;
  WOLFSSL_CTX* context_ = nullptr;
  WOLFSSL* tls_ = nullptr;
  int fd_ = -1;
  bool requestStarted_ = false;
  uint64_t deadline_ = 0, left_ = 0, chunkLeft_ = 0;
  bool chunked_ = false, done_ = false, failed_ = true;
  std::array<char, 8192> scratch_{};
  bool allowed() const;
  bool wait(short);
  bool connect(const Url&);
  bool raw(void*, size_t, bool writing);
  int tlsRead(void*, size_t);
  bool tlsWrite(std::string_view);
  bool line(std::string&, size_t limit);
  bool response(HttpResponse&);
};
// Destination is a trusted app-owned directory fd, leaf has no path components.
// Resume requires a caller-retained strong ETag. No validator => fresh transfer.
// Partial file stays on errors/cancel; only a complete fsynced entity is renamed.
bool download(Http&, std::string_view url, std::string_view headers, int directory, const std::string& leaf,
              std::string& etag, std::atomic<uint64_t>& received, bool (*verify)(int, void*) = nullptr,
              void* context = nullptr);
}  // namespace booksync::posix
