// SPDX-License-Identifier: GPL-3.0-or-later
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include "Protocol.h"
namespace booksync::ipc {
namespace {
bool trustedPeer(int fd) {
#if defined(__linux__)
  struct ucred peer{};
  socklen_t size = sizeof(peer);
  return !::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) && size == sizeof(peer) && peer.uid == ::geteuid();
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__)
  uid_t uid;
  gid_t gid;
  return !::getpeereid(fd, &uid, &gid) && uid == ::geteuid();
#else
  // No credential primitive: fail closed until a platform port supplies one.
  (void)fd;
  return false;
#endif
}
}  // namespace
SocketServer::~SocketServer() {
  if (socket_ >= 0) ::close(socket_);
  // Do not unlink here: another process could replace the path after shutdown.
  // The next locked start validates and removes only a stale owned socket.
}
bool SocketServer::start(const char* runtime) {
  if (socket_ >= 0 || !runtime || !lock_.acquire(runtime)) return false;
  const std::string path = std::string(runtime) + "/library.sock";
  sockaddr_un address{};
  if (path.size() >= sizeof(address.sun_path)) {
    errno = ENAMETOOLONG;
    return false;
  }
  struct stat s{};
  if (!::lstat(path.c_str(), &s)) {
    if (!S_ISSOCK(s.st_mode) || s.st_uid != ::geteuid() || (s.st_mode & 077) || ::unlink(path.c_str())) return false;
  } else if (errno != ENOENT)
    return false;
  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return false;
  if (::fcntl(fd, F_SETFD, FD_CLOEXEC) || ::fcntl(fd, F_SETFL, O_NONBLOCK)) {
    ::close(fd);
    return false;
  }
  address.sun_family = AF_UNIX;
  memcpy(address.sun_path, path.c_str(), path.size() + 1);
  // Directory is 0700; even before chmod no other UID can reach this socket.
  if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) || ::chmod(path.c_str(), 0600) ||
      ::listen(fd, 4)) {
    ::close(fd);
    return false;
  }
  socket_ = fd;
  return true;
}
bool SocketServer::serveOnce(uint64_t deadline, uint32_t connectionWindow) {
  if (socket_ < 0) return false;
  int fd = -1;
  while (fd < 0) {
    const auto now = posix::monotonicMs64();
    if (!now || now >= deadline || deadline - now > 30000) return false;
    pollfd p{socket_, POLLIN, 0};
    const int n = ::poll(&p, 1, static_cast<int>(deadline - now));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    fd = ::accept(socket_, nullptr, nullptr);
    if (fd < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (fd < 0) return false;
  }
  if (connectionWindow) deadline = posix::monotonicMs64() + std::min<uint32_t>(connectionWindow, 30000);
  bool ok = false;
  if (::fcntl(fd, F_SETFD, FD_CLOEXEC) == 0 && trustedPeer(fd)) {
    Message request;
    struct Erase {
      Message& message;
      ~Erase() {
        volatile uint8_t* p = message.body.data();
        for (size_t n = message.body.size(); n; --n) *p++ = 0;
      }
    } erase{request};
    if (receive(fd, request, deadline) && request.command == Command::Hello && !request.response) {
      auto reply = endpoint_.hello(request);
      Erase eraseReply{reply};
      if (send(fd, reply, deadline) && reply.result == Result::Ok && receive(fd, request, deadline) &&
          request.command != Command::Hello && !request.response) {
        reply = endpoint_.handle(request);
        // Commit can outlive the request deadline: close without a false failure
        // ACK. Retry the same token and bytes; durable receipt resolves outcome.
        if (posix::monotonicMs64() < request.deadline) ok = send(fd, reply, std::min(deadline, request.deadline));
      }
    }
  }
  ::close(fd);
  return ok;
}
}  // namespace booksync::ipc
