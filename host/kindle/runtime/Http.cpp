// SPDX-License-Identifier: GPL-3.0-or-later
#include "Http.h"

#include <HalStorage.h>
#include <Logging.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <limits>

#include "Vault.h"
namespace booksync::posix {
namespace {
bool clean(std::string_view s) { return s.find_first_of(std::string_view("\r\n\0", 3)) == s.npos; }
bool integer(std::string_view s, uint64_t& n, int base = 10) {
  if (s.empty()) return false;
  auto r = std::from_chars(s.data(), s.data() + s.size(), n, base);
  return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}
bool sync(int fd) {
  int r;
  do {
    r = fsync(fd);
  } while (r < 0 && errno == EINTR);
  return r == 0;
}
}  // namespace
bool Url::parse(std::string_view value, Url& out) {
  if (value.size() > 2048 || value.substr(0, 8) != "https://" || !clean(value) ||
      value.find_first_of("@#\\ \t") != value.npos)
    return false;
  value.remove_prefix(8);
  const auto end = value.find('/');
  const auto authority = value.substr(0, end);
  if (authority.empty() || authority.find('?') != authority.npos) return false;
  auto colon = authority.find(':');
  // DNS names / IPv4 only in this initial client; refuse ambiguous IPv6 syntax.
  if (colon != authority.npos && authority.find(':', colon + 1) != authority.npos) return false;
  out.host = authority.substr(0, colon);
  out.port = colon == authority.npos ? "443" : std::string(authority.substr(colon + 1));
  uint64_t port;
  if (out.host.empty() || out.host.size() > 253 || !integer(out.port, port) || !port || port > 65535) return false;
  for (char c : out.host)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
      return false;
  std::transform(out.host.begin(), out.host.end(), out.host.begin(),
                 [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; });
  out.port = std::to_string(port);
  out.origin = "https://" + out.host + ":" + out.port;
  out.path = end == value.npos ? "/" : std::string(value.substr(end));
  return true;
}
Http::Http(const HttpOptions& options, const std::atomic<bool>& cancel) : options_(options), cancel_(cancel) {
  if (options_.timeoutMs == 0 || options_.timeoutMs > 30000 || options_.caFile.empty()) return;
  context_ = wolfSSL_CTX_new(wolfTLS_client_method());
  if (!context_) return;
  wolfSSL_CTX_set_verify(context_, SSL_VERIFY_PEER, nullptr);
  if (wolfSSL_CTX_load_verify_locations(context_, options_.caFile.c_str(), nullptr) != SSL_SUCCESS) {
    wolfSSL_CTX_free(context_);
    context_ = nullptr;
  }
}
Http::~Http() {
  close();
  if (context_) wolfSSL_CTX_free(context_);
}
bool Http::allowed() const { return !cancel_.load() && monotonicMs64() < deadline_; }
bool Http::wait(short events) {
  while (allowed()) {
    pollfd p{fd_, events, 0};
    int n = poll(&p, 1, 100);
    if (n > 0) return (p.revents & (events | POLLHUP)) != 0;
    if (n < 0 && errno != EINTR) return false;
  }
  return false;
}
bool Http::raw(void* data, size_t size, bool writing) {
  auto* p = static_cast<uint8_t*>(data);
  while (size && allowed()) {
    if (!wait(writing ? POLLOUT : POLLIN)) return false;
#ifdef MSG_NOSIGNAL
    auto n = writing ? ::send(fd_, p, size, MSG_NOSIGNAL) : ::recv(fd_, p, size, 0);
#else
    auto n = writing ? ::send(fd_, p, size, 0) : ::recv(fd_, p, size, 0);
#endif
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n <= 0) return false;
    p += n;
    size -= n;
  }
  return size == 0;
}
bool Http::connect(const Url& url) {
  if (!context_ || (options_.tailnetRequired && (options_.proxyHost.empty() || !options_.proxyPort))) return false;
  const bool proxy = !options_.proxyHost.empty();
  addrinfo hint{};
  hint.ai_socktype = SOCK_STREAM;
  hint.ai_family = AF_UNSPEC;
  // The proxy endpoint must be numeric: no origin DNS occurs in SOCKS mode.
  if (proxy) hint.ai_flags = AI_NUMERICHOST;
  addrinfo* addresses = nullptr;
  const auto port = proxy ? std::to_string(options_.proxyPort) : url.port;
  if (getaddrinfo(proxy ? options_.proxyHost.c_str() : url.host.c_str(), port.c_str(), &hint, &addresses)) return false;
  for (auto* a = addresses; a && allowed(); a = a->ai_next) {
    fd_ = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (fd_ < 0) continue;
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    bool ok = fcntl(fd_, F_SETFD, FD_CLOEXEC) == 0 && fcntl(fd_, F_SETFL, O_NONBLOCK) == 0;
    if (ok && ::connect(fd_, a->ai_addr, a->ai_addrlen)) {
      ok = errno == EINPROGRESS && wait(POLLOUT);
      int error = 0;
      socklen_t n = sizeof(error);
      ok = ok && !getsockopt(fd_, SOL_SOCKET, SO_ERROR, &error, &n) && !error;
    }
    if (ok) break;
    ::close(fd_);
    fd_ = -1;
  }
  freeaddrinfo(addresses);
  if (fd_ < 0) return false;
  if (proxy) {
    uint8_t hello[3]{5, 1, 0}, reply[4]{};
    if (!raw(hello, 3, true) || !raw(reply, 2, false) || reply[0] != 5 || reply[1] != 0) return false;
    // SOCKS5 DOMAIN address type delegates name resolution to Tailscale.
    auto* p = reinterpret_cast<uint8_t*>(scratch_.data());
    p[0] = 5;
    p[1] = 1;
    p[2] = 0;
    p[3] = 3;
    p[4] = url.host.size();
    memcpy(p + 5, url.host.data(), url.host.size());
    uint64_t portValue = 0;
    integer(url.port, portValue);
    p[5 + url.host.size()] = portValue >> 8;
    p[6 + url.host.size()] = portValue & 255;
    if (!raw(p, 7 + url.host.size(), true) || !raw(reply, 4, false) || reply[0] != 5 || reply[1] != 0 || reply[2] != 0)
      return false;
    size_t n = reply[3] == 1 ? 4 : reply[3] == 4 ? 16 : 0;
    if (reply[3] == 3) {
      uint8_t len;
      if (!raw(&len, 1, false)) return false;
      n = len;
    }
    if (!n || !raw(p, n + 2, false)) return false;
  }
  tls_ = wolfSSL_new(context_);
  if (!tls_ || wolfSSL_set_fd(tls_, fd_) != SSL_SUCCESS ||
      wolfSSL_check_domain_name(tls_, url.host.c_str()) != SSL_SUCCESS ||
      wolfSSL_UseSNI(tls_, WOLFSSL_SNI_HOST_NAME, url.host.data(), url.host.size()) != SSL_SUCCESS)
    return false;
  wolfSSL_set_using_nonblock(tls_, 1);
  while (allowed()) {
    int r = wolfSSL_connect(tls_);
    if (r == SSL_SUCCESS) return true;
    int e = wolfSSL_get_error(tls_, r);
    if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) return false;
    if (!wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT)) return false;
  }
  return false;
}
int Http::tlsRead(void* out, size_t n) {
  while (allowed()) {
    int r = wolfSSL_read(tls_, out, std::min(n, size_t(16384)));
    if (r > 0) return r;
    int e = wolfSSL_get_error(tls_, r);
    if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) return -1;
    if (!wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT)) return -1;
  }
  return -1;
}
bool Http::tlsWrite(std::string_view s) {
  while (!s.empty() && allowed()) {
    int r = wolfSSL_write(tls_, s.data(), std::min(s.size(), size_t(16384)));
    if (r > 0) {
      s.remove_prefix(r);
      continue;
    }
    int e = wolfSSL_get_error(tls_, r);
    if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) return false;
    if (!wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT)) return false;
  }
  return s.empty();
}
bool Http::line(std::string& out, size_t limit) {
  out.clear();
  while (out.size() < limit) {
    char c;
    if (tlsRead(&c, 1) != 1) return false;
    if (c == '\n') {
      if (out.empty() || out.back() != '\r') return false;
      out.pop_back();
      return true;
    }
    if (c == '\0') return false;
    out += c;
  }
  return false;
}
bool Http::response(HttpResponse& out) {
  std::string s;
  s.reserve(2048);
  if (!line(s, 256) || s.size() < 12 || (s.substr(0, 9) != "HTTP/1.1 " && s.substr(0, 9) != "HTTP/1.0 ")) return false;
  uint64_t status = 0;
  if (!integer(std::string_view(s).substr(9, 3), status) || status < 200 || status > 599) return false;
  out = {};
  out.status = status;
  size_t bytes = 0;
  bool transfer = false;
  while (line(s, 2048)) {
    bytes += s.size() + 2;
    if (bytes > 8192) return false;
    if (s.empty()) {
      if (transfer && out.lengthKnown) return false;
      if (out.status == 204 || out.status == 304) {
        out.lengthKnown = true;
        out.length = 0;
      }
      if (!transfer && !out.lengthKnown) return false;  // never infer success from EOF
      chunked_ = transfer;
      left_ = out.length;
      done_ = !transfer && !left_;
      failed_ = false;
      return true;
    }
    auto colon = s.find(':');
    if (colon == s.npos) return false;
    std::string name = s.substr(0, colon);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; });
    std::string value = s.substr(colon + 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(0, 1);
    if (name == "content-length") {
      if (out.lengthKnown || !integer(value, out.length)) return false;
      out.lengthKnown = true;
    } else if (name == "transfer-encoding") {
      if (transfer || value != "chunked") return false;
      transfer = true;
    } else if (name == "etag") {
      if (!out.etag.empty()) return false;
      out.etag = value;
    } else if (name == "content-range") {
      if (!out.range.empty()) return false;
      out.range = value;
    } else if (name == "location") {
      if (!out.location.empty()) return false;
      out.location = value;
    } else if (name == "content-encoding" && value != "identity")
      return false;
  }
  return false;
}
bool Http::open(std::string_view value, std::string_view method, std::string_view headers, std::string_view body,
                HttpResponse& reply, unsigned redirects) {
  requestStarted_ = false;
  close();
  if (redirects > 3 || (method != "GET" && method != "POST" && method != "PUT") || headers.size() > 4096 ||
      body.size() > 65536)
    return false;
  // Headers are adapter-generated. Reject NUL / malformed line termination.
  if (headers.find('\0') != headers.npos || (!headers.empty() && !headers.ends_with("\r\n"))) return false;
  Url url;
  if (!Url::parse(value, url)) return false;
  deadline_ = monotonicMs64() + options_.timeoutMs;
  const auto initial = url.origin;
  for (unsigned hop = 0;; ++hop) {
    if (!connect(url)) {
      close();
      return false;
    }
    std::string request;
    request.reserve(512 + headers.size());
    request.append(method);
    request += ' ';
    request += url.path;
    request += " HTTP/1.1\r\nHost: ";
    request += url.host;
    request += ':';
    request += url.port;
    request += "\r\nConnection: close\r\nAccept-Encoding: identity\r\n";
    request += headers;
    request += "Content-Length: ";
    request += std::to_string(body.size());
    request += "\r\n\r\n";
    requestStarted_ = true;
    bool ok = tlsWrite(request) && tlsWrite(body) && response(reply);
    wipe(request.data(), request.size());
    if (!ok) {
      close();
      return false;
    }
    if (reply.status != 301 && reply.status != 302 && reply.status != 303 && reply.status != 307 && reply.status != 308)
      return true;
    // Never replay mutation bodies; authenticated redirects stay same-origin.
    if (method != "GET" || hop >= redirects || reply.location.empty()) {
      close();
      return false;
    }
    Url next;
    std::string target = reply.location.front() == '/' ? url.origin + reply.location : reply.location;
    if (!Url::parse(target, next) || next.origin != initial) {
      close();
      return false;
    }
    const auto deadline = deadline_;
    close();
    deadline_ = deadline;
    url = std::move(next);
  }
}
int Http::read(void* out, size_t capacity) {
  if (failed_ || !allowed() || !capacity) return -1;
  if (done_) return 0;
  if (chunked_ && !chunkLeft_) {
    std::string s;
    s.reserve(128);
    if (!line(s, 128) || !integer(s, chunkLeft_, 16) || chunkLeft_ > 512ull * 1024 * 1024) {
      failed_ = true;
      return -1;
    }
    if (!chunkLeft_) {
      if (!line(s, 2) || !s.empty()) {
        failed_ = true;
        return -1;
      }
      done_ = true;
      return 0;
    }
  }
  auto& remaining = chunked_ ? chunkLeft_ : left_;
  int n = tlsRead(out, std::min<uint64_t>(capacity, remaining));
  if (n <= 0) {
    failed_ = true;
    return -1;
  }
  remaining -= n;
  // Header/handshake time is bounded by open(); a progressing body gets a new
  // idle window so a large book can stream longer than one request timeout.
  deadline_ = monotonicMs64() + options_.timeoutMs;
  if (!remaining) {
    if (chunked_) {
      char end[2];
      if (tlsRead(end, 1) != 1 || tlsRead(end + 1, 1) != 1 || end[0] != '\r' || end[1] != '\n') {
        failed_ = true;
        return -1;
      }
    } else
      done_ = true;
  }
  return n;
}
bool Http::finish() { return !failed_ && done_ && allowed(); }
void Http::close() {
  if (tls_) {
    wolfSSL_free(tls_);
    tls_ = nullptr;
  }
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
  failed_ = true;
  done_ = false;
  left_ = chunkLeft_ = 0;
  chunked_ = false;
}
bool download(Http& http, std::string_view url, std::string_view headers, int dir, const std::string& leaf,
              std::string& etag, std::atomic<uint64_t>& received, bool (*verify)(int, void*), void* context) {
  if (leaf.empty() || leaf.size() > 180 || leaf == "." || leaf == ".." || leaf.find_first_of("/\\") != leaf.npos ||
      leaf.find('\0') != leaf.npos)
    return false;
  struct stat existing{};
  if (!fstatat(dir, leaf.c_str(), &existing, AT_SYMLINK_NOFOLLOW) || errno != ENOENT) return false;
  const auto partial = leaf + ".partial";
  int fd = openat(dir, partial.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
  if (fd < 0) return false;
  struct stat st{};
  bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_nlink == 1;
  uint64_t offset = ok ? st.st_size : 0;
  bool strong = etag.size() >= 2 && etag.front() == '"' && etag.back() == '"' && clean(etag);
  if (!strong) offset = 0;
  std::string requestHeaders(headers);
  if (offset) {
    requestHeaders += "Range: bytes=" + std::to_string(offset) + "-\r\nIf-Range: " + etag + "\r\n";
  }
  HttpResponse response;
  ok = ok && http.open(url, "GET", requestHeaders, {}, response);
  if (ok && offset && response.status == 206) {
    uint64_t start = 0, end = 0, total = 0;
    auto range = std::string_view(response.range);
    auto dash = range.find('-'), slash = range.find('/');
    ok = range.starts_with("bytes ") && dash != range.npos && slash != range.npos && dash > 6 && slash > dash &&
         integer(range.substr(6, dash - 6), start) && integer(range.substr(dash + 1, slash - dash - 1), end) &&
         integer(range.substr(slash + 1), total) && start == offset && end >= start && end < total &&
         end == total - 1 && response.lengthKnown && response.length == end - start + 1 && response.etag == etag;
  } else if (ok && response.status == 200) {
    offset = 0;
    ok = ftruncate(fd, 0) == 0;
  } else
    ok = false;
  if (ok) ok = lseek(fd, offset, SEEK_SET) == static_cast<off_t>(offset);
  if (ok) etag = response.etag;
  received = offset;
  // Host worker stack is a POSIX thread stack, not a constrained firmware task.
  std::array<uint8_t, 8192> buffer{};
  while (ok) {
    int n = http.read(buffer.data(), buffer.size());
    if (n == 0) break;
    if (n < 0) {
      ok = false;
      break;
    }
    if (received.load() + n > 512ull * 1024 * 1024) {
      ok = false;
      break;
    }
    size_t at = 0;
    while (at < static_cast<size_t>(n)) {
      auto r = ::write(fd, buffer.data() + at, n - at);
      if (r < 0 && errno == EINTR) continue;
      if (r <= 0) {
        ok = false;
        break;
      }
      at += r;
    }
    received.fetch_add(at);
  }
  ok = ok && http.finish() && (!verify || verify(fd, context)) && sync(fd);
  if (::close(fd)) ok = false;
  if (ok) ok = renameat(dir, partial.c_str(), dir, leaf.c_str()) == 0 && sync(dir);
  http.close();
  if (!ok) LOG_ERR("HTTP", "Transfer incomplete");
  return ok;
}
}  // namespace booksync::posix
