// SPDX-License-Identifier: GPL-3.0-or-later
#include "Tailnet.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "HalStorage.h"
#include "Vault.h"
namespace booksync::posix {
bool Tailnet::request(std::string_view method, std::string_view path, std::string_view content) {
  wipe(body_.data(), body_.size());
  body_.clear();
  body_.reserve(12288);
  auto name = directory_ + "/tailscale/tailscaled.sock";
  struct stat st{};
  if (lstat(name.c_str(), &st) || !S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) return false;
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (name.size() >= sizeof(address.sun_path)) return false;
  memcpy(address.sun_path, name.c_str(), name.size() + 1);
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return false;
  if (fcntl(fd, F_SETFD, FD_CLOEXEC) || fcntl(fd, F_SETFL, O_NONBLOCK)) {
    close(fd);
    return false;
  }
#ifdef SO_NOSIGPIPE
  int one = 1;
  if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one))) {
    close(fd);
    return false;
  }
#endif
  const auto deadline = monotonicMs64() + 2000;
  auto ready = [&](short events) {
    for (;;) {
      auto now = monotonicMs64();
      if (!now || now >= deadline) return false;
      pollfd wait{fd, events, 0};
      int result = poll(&wait, 1, int(deadline - now));
      if (result < 0 && errno == EINTR) continue;
      return result > 0 && !(wait.revents & (POLLERR | POLLNVAL));
    }
  };
  bool ok = connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;
  if (!ok && errno == EINPROGRESS && ready(POLLOUT)) {
    int error = 0;
    socklen_t bytes = sizeof(error);
    ok = !getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &bytes) && !error;
  }
  std::string headers =
      std::string(method) + " " + std::string(path) +
      " HTTP/1.0\r\nHost: local-tailscaled.sock\r\nContent-Type: application/json\r\nContent-Length: " +
      std::to_string(content.size()) + "\r\nConnection: close\r\n\r\n" + std::string(content);
  size_t at = 0;
  while (ok && at < headers.size()) {
    if (!ready(POLLOUT)) {
      ok = false;
      break;
    }
#ifdef MSG_NOSIGNAL
    auto n = send(fd, headers.data() + at, headers.size() - at, MSG_NOSIGNAL);
#else
    auto n = send(fd, headers.data() + at, headers.size() - at, 0);
#endif
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n <= 0) {
      ok = false;
      break;
    }
    at += n;
  }
  char chunk[256];
  while (ok) {
    if (!ready(POLLIN)) {
      ok = false;
      break;
    }
    auto n = recv(fd, chunk, sizeof(chunk), 0);
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n < 0 || body_.size() + size_t(n) > 12288) {
      ok = false;
      break;
    }
    if (!n) break;
    body_.append(chunk, n);
  }
  close(fd);
  auto split = body_.find("\r\n\r\n");
  if (!ok || split == body_.npos || split > 4096 || body_.size() - split - 4 > 8192 ||
      (body_.compare(0, 12, "HTTP/1.0 200") && body_.compare(0, 12, "HTTP/1.1 200")))
    return false;
  bool lengthKnown = false;
  size_t expected = 0;
  size_t line = body_.find("\r\n") + 2;
  while (line < split) {
    auto end = body_.find("\r\n", line), colon = body_.find(':', line);
    if (end == body_.npos || colon == body_.npos || colon >= end) return false;
    auto key = body_.substr(line, colon - line);
    for (auto& c : key)
      if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A');
    auto value = std::string_view(body_).substr(colon + 1, end - colon - 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
    if (key == "transfer-encoding") return false;  // close-delimited HTTP/1.0 only
    if (key == "content-length") {
      if (lengthKnown || value.empty()) return false;
      lengthKnown = true;
      for (char c : value) {
        if (c < '0' || c > '9' || expected > 8192) return false;
        expected = expected * 10 + c - '0';
      }
      if (expected > 8192) return false;
    }
    line = end + 2;
  }
  if (lengthKnown && expected != body_.size() - split - 4) return false;
  body_.erase(0, split + 4);
  return true;
}
wire::Id Tailnet::command(std::string_view op, wire::Value& out) {
  struct Clear {
    std::string& body;
    wire::Value& value;
    ~Clear() {
      wipe(body.data(), body.size());
      body.clear();
      value.clear();
    }
  } clear{body_, reply_};
  auto error = [&](std::string_view code) {
    auto n = out.object();
    out.set(n, "error", out.text(code));
    return n;
  };
  if (directory_.empty()) return error("unavailable");
  if (op == "network.pair" && monotonicMs64() >= pairUntil_) {
    if (!request("POST", "/localapi/v0/start", "{}") ||
        !request(
            "PATCH", "/localapi/v0/prefs",
            R"({"WantRunning":true,"WantRunningSet":true,"CorpDNS":false,"CorpDNSSet":true,"RunSSH":false,"RunSSHSet":true})") ||
        !request("POST", "/localapi/v0/login-interactive"))
      return error("unavailable");
    pairUntil_ = monotonicMs64() + 120000;
  }
  if (op != "network.pair" && op != "network.status") return error("unsupported");
  if (!request("GET", "/localapi/v0/status?peers=false")) return error("unavailable");
  auto parsed = reply_.parse(body_);
  if (!parsed) {
    wipe(body_.data(), body_.size());
    body_.clear();
    return error("invalid");
  }
  auto n = out.object();
  auto state = reply_.str(reply_.get(parsed, "BackendState"));
  out.set(n, "state", out.text(state));
  if (state == "Running") pairUntil_ = 0;
  auto url = reply_.str(reply_.get(parsed, "AuthURL"));
  // Only the official login challenge may enter the transient QR IPC field.
  // No status/cache/diagnostic publication retains it.
  if (op == "network.pair" && !url.empty()) {
    if (url.size() > 2048 || url.substr(0, 30) != "https://login.tailscale.com/a/" ||
        url.find_first_of("\r\n\t ") != url.npos) {
      reply_.clear();
      wipe(body_.data(), body_.size());
      body_.clear();
      return error("invalid");
    }
    out.set(n, "login_url", out.text(url));
  }
  reply_.clear();
  wipe(body_.data(), body_.size());
  body_.clear();
  return n;
}
}  // namespace booksync::posix
