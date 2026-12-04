// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "HalStorage.h"
#include "booksync/storage/LifecycleJournal.h"

namespace booksync::ipc {
constexpr size_t HeaderBytes = 72, MaxBody = 4096;
constexpr uint16_t ProtocolVersion = 1;
constexpr uint64_t Capabilities = 3;  // Local journal receipts + local status only.
enum class Command : uint16_t { Hello = 1, Status = 2, Capture = 3, Library = 32 };
constexpr size_t bodyLimit(Command command, bool response = false) {
  return command == Command::Library ? (response ? 128 * 1024 : 8192) : MaxBody;
}
enum class Result : uint32_t {
  Ok,
  Invalid,
  VersionMismatch,
  Unavailable,
  Expired,
  StaleAccount,
  Conflict,
  StorageError,
  Capacity
};
struct Message {
  Command command = Command::Hello;
  uint64_t request = 0, epoch = 0, view = 0, deadline = 0;
  std::array<uint8_t, 16> token{};
  bool response = false;
  Result result = Result::Ok;
  std::vector<uint8_t> body;  // Host-only, bounded before allocation by codec.
};
bool encodeHeader(const Message&, std::array<uint8_t, HeaderBytes>&);
bool decodeHeader(const std::array<uint8_t, HeaderBytes>&, Message&, size_t& bodyBytes);
bool receive(int fd, Message&, uint64_t connectionDeadline);
bool send(int fd, const Message&, uint64_t connectionDeadline);
std::vector<uint8_t> helloBody(const std::string& product, uint64_t capabilities);

// Local, durable receipt store over the unchanged firmware journal. No remote
// execution is advertised. Receipts are retained: capacity refuses new work,
// never evicts tokens, and replay survives process death/lost replies.
class Endpoint {
 public:
  Endpoint(storage::PublishPaths paths, std::string product, uint64_t epoch, storage::JournalLimits limits = {});
  using Dispatch = void (*)(void*, const Message&, Message&);
  void extension(uint64_t capabilities, Dispatch dispatch, void* context) {
    capabilities_ = (Capabilities & ~uint64_t{1}) | capabilities;
    dispatch_ = dispatch;
    context_ = context;
  }
  bool recover();
  Message hello(const Message&) const;
  Message handle(const Message&);

 private:
  storage::PublishPaths paths_;
  storage::LifecycleJournal journal_;
  std::string product_;
  uint64_t epoch_;
  uint64_t capabilities_ = Capabilities;
  Dispatch dispatch_ = nullptr;
  void* context_ = nullptr;
  // Reused host worker scratch rather than a large stack frame per request.
  std::array<char, 3 * storage::LifecycleJournal::MaxIdentity + storage::LifecycleJournal::MaxPayload +
                       storage::LifecycleJournal::MaxCheckpoint>
      scratch_{};
};
class SocketServer {
 public:
  explicit SocketServer(Endpoint& endpoint) : endpoint_(endpoint) {}
  ~SocketServer();
  SocketServer(const SocketServer&) = delete;
  SocketServer& operator=(const SocketServer&) = delete;
  bool start(const char* privateRuntimeDirectory);
  // One connection: exact Hello then one command. Deadline caps the complete
  // exchange; partial/silent peers cannot monopolize the single worker forever.
  bool serveOnce(uint64_t deadline, uint32_t connectionWindow = 0);

 private:
  Endpoint& endpoint_;
  posix::ProcessLock lock_;
  int socket_ = -1;
};
}  // namespace booksync::ipc
