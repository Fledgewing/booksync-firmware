// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>

#include "Dispatch.h"
#include "Library.h"
#include "booksync/system/Version.h"
namespace {
volatile sig_atomic_t stopped = 0;
void stop(int) { stopped = 1; }
}  // namespace
// No URLs/users/secrets in argv or logs. Caller opens a protected configuration
// file as stdin: newline-separated private path, managed root, hardware identity file,
// CA path, numeric proxy address, proxy port. No password is configured here.
int main(int argc, char**) {
  if (argc != 1) return 2;
  umask(077);
  signal(SIGINT, stop);
  signal(SIGTERM, stop);
  signal(SIGPIPE, SIG_IGN);
  std::array<std::string, 6> config;
  size_t total = 0;
  for (auto& line : config) {
    char c;
    while (true) {
      auto n = ::read(STDIN_FILENO, &c, 1);
      if (n != 1) return 2;
      if (c == '\n') break;
      if (c == 0 || c == '\r' || line.size() >= 1024 || ++total > 4096) return 2;
      line += c;
    }
  }
  uint32_t port = 0;
  for (char c : config[5]) {
    if (c < '0' || c > '9' || port > 6553) return 2;
    port = port * 10 + c - '0';
  }
  if (!port || port > 65535) return 2;
  // One private lock is held by SocketServer before touching vault/storage.
  uint64_t epoch = 0;
  if (!booksync::posix::entropy(reinterpret_cast<uint8_t*>(&epoch), sizeof(epoch), nullptr) || !epoch) return 3;
  booksync::ipc::Endpoint endpoint({"/receipts", "/receipts.tmp", "/receipts.bak"}, booksync::version::product(),
                                   epoch);
  booksync::ipc::SocketServer socket(endpoint);
  if (!socket.start(config[0].c_str()) || !Storage.mount(config[1].c_str()) || !endpoint.recover()) return 3;
  // A model-verified hardware identity source is supplied by the supervisor.
  // Read it independently of the vault; a display label is not device binding.
  if (!HalStorage::validPath(config[2].c_str())) return 3;
  int identityFile = ::open(config[2].c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  struct stat identityMetadata{};
  if (identityFile < 0) return 3;
  bool identitySafe = !::fstat(identityFile, &identityMetadata) && S_ISREG(identityMetadata.st_mode) &&
                      (identityMetadata.st_uid == 0 || identityMetadata.st_uid == ::geteuid()) &&
                      !(identityMetadata.st_mode & 022);
  std::array<char, 257> identity{};
  size_t identityBytes = 0;
  while (identitySafe && identityBytes < identity.size()) {
    auto n = ::read(identityFile, identity.data() + identityBytes, identity.size() - identityBytes);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) {
      identitySafe = false;
      break;
    }
    if (!n) break;
    identityBytes += n;
  }
  if (::close(identityFile)) identitySafe = false;
  booksync::posix::Vault vault;
  bool opened = identitySafe && identityBytes && identityBytes < identity.size() &&
                vault.open(config[0].c_str(), {identity.data(), identityBytes});
  booksync::posix::wipe(identity.data(), identity.size());
  if (!opened) return 3;
  int dir = Storage.duplicateRoot();
  if (dir < 0) return 3;
  booksync::posix::HttpOptions options;
  options.caFile = config[3];
  options.proxyHost = config[4];
  options.proxyPort = port;
  std::atomic<bool> cancel{false};
  auto adapter = booksync::posix::defaultReaderAdapter(options, cancel);
  if (!adapter) {
    LOG_ERR("DAEMON", "Adapter allocation failed");
    ::close(dir);
    return 3;
  }
  // ~300 KiB host-only Library workspace: too large for a firmware task stack.
  auto library = makeUniqueNoThrow<booksync::posix::ReaderLibrary>(*adapter, vault, dir, cancel);
  if (!library) {
    LOG_ERR("DAEMON", "Library allocation failed");
    ::close(dir);
    return 3;
  }
  library->restore();  // Missing/invalid saved credentials leaves explicit sign-in needed.
  endpoint.extension(booksync::posix::ReaderCapabilities, booksync::posix::dispatchLibrary,
                     static_cast<booksync::Library*>(library.get()));
  while (!stopped) socket.serveOnce(booksync::posix::monotonicMs64() + 30000);
  cancel = true;
  library.reset();
  ::close(dir);
  return 0;
}
