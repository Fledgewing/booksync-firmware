// SPDX-License-Identifier: GPL-3.0-or-later
#include "Protocol.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>
namespace booksync::ipc {
namespace {
void put(uint8_t* p, uint64_t n, unsigned bytes) {
  while (bytes--) {
    *p++ = n;
    n >>= 8;
  }
}
uint64_t get(const uint8_t* p, unsigned bytes) {
  uint64_t n = 0;
  for (unsigned i = 0; i < bytes; ++i) n |= uint64_t(p[i]) << (8 * i);
  return n;
}
bool allowed(Command c) {
  return c == Command::Hello || c == Command::Status || c == Command::Capture || c == Command::Library;
}
bool nonzero(const std::array<uint8_t, 16>& token) {
  for (auto n : token)
    if (n) return true;
  return false;
}
bool transfer(int fd, uint8_t* p, size_t bytes, uint64_t deadline, bool writing) {
  while (bytes) {
    const auto now = posix::monotonicMs64();
    if (!now || now >= deadline) {
      errno = ETIMEDOUT;
      return false;
    }
    pollfd f{fd, short(writing ? POLLOUT : POLLIN), 0};
    const int ready = ::poll(&f, 1, static_cast<int>(std::min<uint64_t>(deadline - now, 30000)));
    if (ready < 0 && errno == EINTR) continue;
    if (ready <= 0) {
      if (!ready) errno = ETIMEDOUT;
      return false;
    }
    // Nonblocking operations even if caller supplied a blocking descriptor.
#ifdef MSG_NOSIGNAL
    constexpr int noSignal = MSG_NOSIGNAL;
#else
    constexpr int noSignal = 0;
#endif
    const auto n = writing ? ::send(fd, p, bytes, MSG_DONTWAIT | noSignal) : ::recv(fd, p, bytes, MSG_DONTWAIT);
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n <= 0) return false;
    p += n;
    bytes -= n;
  }
  return true;
}
Message response(const Message& in, Result result) {
  Message out;
  out.command = in.command;
  out.request = in.request;
  out.epoch = in.epoch;
  out.view = in.view;
  out.deadline = in.deadline;
  out.token = in.token;
  out.response = true;
  out.result = result;
  return out;
}
void receipt(Message& out, uint64_t id) {
  out.body.resize(8);
  put(out.body.data(), id, 8);
}
}  // namespace
bool encodeHeader(const Message& m, std::array<uint8_t, HeaderBytes>& h) {
  if (!allowed(m.command) || !m.request || m.body.size() > bodyLimit(m.command, m.response) ||
      m.result > Result::Capacity || (!m.response && m.result != Result::Ok))
    return false;
  h.fill(0);
  memcpy(h.data(), "BSIP", 4);
  put(h.data() + 4, ProtocolVersion, 2);
  put(h.data() + 6, uint16_t(m.command), 2);
  put(h.data() + 8, m.body.size(), 4);
  put(h.data() + 12, m.response ? 1 : 0, 4);
  put(h.data() + 16, m.request, 8);
  put(h.data() + 24, m.epoch, 8);
  put(h.data() + 32, m.view, 8);
  put(h.data() + 40, m.deadline, 8);
  memcpy(h.data() + 48, m.token.data(), 16);
  put(h.data() + 64, uint32_t(m.result), 4);
  return true;
}
bool decodeHeader(const std::array<uint8_t, HeaderBytes>& h, Message& m, size_t& count) {
  if (memcmp(h.data(), "BSIP", 4) || get(h.data() + 4, 2) != ProtocolVersion || get(h.data() + 12, 4) > 1 ||
      get(h.data() + 68, 4) ||
      get(h.data() + 8, 4) > bodyLimit(Command(get(h.data() + 6, 2)), get(h.data() + 12, 4) != 0) ||
      get(h.data() + 64, 4) > uint32_t(Result::Capacity))
    return false;
  m = {};
  m.command = Command(get(h.data() + 6, 2));
  m.response = get(h.data() + 12, 4);
  m.request = get(h.data() + 16, 8);
  m.epoch = get(h.data() + 24, 8);
  m.view = get(h.data() + 32, 8);
  m.deadline = get(h.data() + 40, 8);
  memcpy(m.token.data(), h.data() + 48, 16);
  m.result = Result(get(h.data() + 64, 4));
  count = get(h.data() + 8, 4);
  return allowed(m.command) && m.request && (m.response || m.result == Result::Ok);
}
bool receive(int fd, Message& m, uint64_t deadline) {
  std::array<uint8_t, HeaderBytes> h{};
  size_t n = 0;
  if (!transfer(fd, h.data(), h.size(), deadline, false) || !decodeHeader(h, m, n)) return false;
  const auto now = posix::monotonicMs64();
  if (!m.deadline || m.deadline <= now || m.deadline - now > 30000) {
    errno = ETIMEDOUT;
    return false;
  }
  m.body.resize(n);
  return transfer(fd, m.body.data(), n, std::min(deadline, m.deadline), false);
}
bool send(int fd, const Message& m, uint64_t deadline) {
#ifdef SO_NOSIGPIPE
  int one = 1;
  if (::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one))) return false;
#endif
  std::array<uint8_t, HeaderBytes> h{};
  return encodeHeader(m, h) && transfer(fd, h.data(), h.size(), deadline, true) &&
         transfer(fd, const_cast<uint8_t*>(m.body.data()), m.body.size(), deadline, true);
}
std::vector<uint8_t> helloBody(const std::string& product, uint64_t caps) {
  if (product.empty() || product.size() > 64 || product.find('\0') != std::string::npos) return {};
  std::vector<uint8_t> b(2 + product.size() + 8);
  put(b.data(), product.size(), 2);
  memcpy(b.data() + 2, product.data(), product.size());
  put(b.data() + 2 + product.size(), caps, 8);
  return b;
}
Endpoint::Endpoint(storage::PublishPaths paths, std::string product, uint64_t epoch, storage::JournalLimits limits)
    : paths_(paths), journal_(paths, limits), product_(std::move(product)), epoch_(epoch) {}
bool Endpoint::recover() {
  return epoch_ && !helloBody(product_, 0).empty() && journal_.recover() == storage::JournalResult::Ok;
}
Message Endpoint::hello(const Message& in) const {
  auto out = response(in, Result::VersionMismatch);
  out.epoch = epoch_;
  const auto& b = in.body;
  if (in.response || in.command != Command::Hello || in.epoch || in.view || nonzero(in.token) || b.size() < 10)
    return out;
  const auto n = get(b.data(), 2);
  if (!n || n > 64 || b.size() != 2 + n + 8 || n != product_.size() || memcmp(b.data() + 2, product_.data(), n) ||
      (get(b.data() + 2 + n, 8) & ~capabilities_))
    return out;
  out.result = Result::Ok;
  out.body = helloBody(product_, capabilities_);
  return out;
}
Message Endpoint::handle(const Message& in) {
  auto out = response(in, Result::Invalid);
  const auto now = posix::monotonicMs64();
  if (in.response || !in.request || in.body.size() > bodyLimit(in.command, false)) return out;
  if (!now || in.deadline <= now || in.deadline - now > 30000) {
    out.result = Result::Expired;
    return out;
  }
  if (journal_.verify() != storage::JournalResult::Ok) {
    out.result = Result::StorageError;
    return out;
  }
  if (in.epoch != epoch_) {
    out.result = Result::StaleAccount;
    return out;
  }
  if (in.command == Command::Library) {
    if (dispatch_ && !nonzero(in.token))
      dispatch_(context_, in, out);
    else
      out.result = Result::Unavailable;
    return out;
  }
  // Extended reader composition never persists arbitrary Capture payloads.
  if (dispatch_ && in.command == Command::Capture) {
    out.result = Result::Unavailable;
    return out;
  }
  if (in.command == Command::Status) {
    if (!in.body.empty() || nonzero(in.token)) return out;
    storage::JournalUsage usage{};
    if (journal_.usage(usage) != storage::JournalResult::Ok) {
      out.result = Result::StorageError;
      return out;
    }
    out.result = Result::Ok;
    out.body.resize(16);
    put(out.body.data(), usage.pending, 4);
    put(out.body.data() + 4, usage.entryLimit, 4);
    put(out.body.data() + 8, usage.bytes, 4);
    put(out.body.data() + 12, usage.byteLimit, 4);
    return out;
  }
  if (in.command != Command::Capture || !nonzero(in.token) || in.body.empty() || in.body.size() > 1024) return out;
  // Opaque capture bytes. No pathname, shell, URL, account or credential command
  // exists in this foundation protocol. Future Library serialization is versioned.
  char token[33]{};
  static constexpr char hex[] = "0123456789abcdef";
  for (unsigned i = 0; i < 16; ++i) {
    token[2 * i] = hex[in.token[i] >> 4];
    token[2 * i + 1] = hex[in.token[i] & 15];
  }
  char epoch[17]{};
  for (unsigned i = 0; i < 16; ++i) epoch[i] = hex[(epoch_ >> (4 * (15 - i))) & 15];
  uint64_t after = 0, id = 0;
  for (;;) {
    const auto found = journal_.next("local-ipc-v1", epoch, after, id);
    if (found == storage::JournalResult::NotFound) break;
    if (found != storage::JournalResult::Ok) {
      out.result = Result::StorageError;
      return out;
    }
    storage::JournalEntry entry;
    if (journal_.read(id, entry, scratch_.data(), scratch_.size()) != storage::JournalResult::Ok) {
      out.result = Result::StorageError;
      return out;
    }
    if (entry.document == token) {
      if (entry.payload != std::string_view(reinterpret_cast<const char*>(in.body.data()), in.body.size())) {
        out.result = Result::Conflict;
        return out;
      }
      // Retry the directory barrier before confirming an uncertain prior publish.
      if (journal_.verify() != storage::JournalResult::Ok || !storage::FilePublish::syncParent(paths_.current)) {
        out.result = Result::StorageError;
        return out;
      }
      out.result = Result::Ok;
      receipt(out, id);
      return out;
    }
    after = id;
  }
  storage::JournalEntry entry;
  entry.adapter = "local-ipc-v1";
  entry.owner = epoch;
  entry.document = token;
  entry.payload = {reinterpret_cast<const char*>(in.body.data()), in.body.size()};
  const auto result = journal_.enqueue(entry, id);
  if (result != storage::JournalResult::Ok) {
    out.result = result == storage::JournalResult::Capacity ? Result::Capacity : Result::StorageError;
    // Never ACK uncertainty; next connection recovers visible complete generations.
    recover();
    return out;
  }
  out.result = Result::Ok;
  receipt(out, id);
  return out;
}
}  // namespace booksync::ipc
