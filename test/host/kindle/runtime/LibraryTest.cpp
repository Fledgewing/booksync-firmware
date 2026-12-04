#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include "Dispatch.h"
#include "Library.h"
using namespace booksync;
// A second backend implements neutral semantics only. No vendor routes/DTOs.
class OtherAdapter final : public posix::ReaderAdapter, public CatalogSource {
 public:
  std::atomic<bool> hold{false};
  std::atomic<bool>* cancelFlag = nullptr;
  bool authenticated = false;
  unsigned at = 0;
  Capabilities capabilities() const override {
    Capabilities c;
    c.catalog = true;
    c.delivery = true;
    return c;
  }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  bool prepare(AccountEntry& entry, CredentialCapture& capture) override {
    return capture.capture(LoginKind::Acquisition, entry.server.data(), entry.user.data(), entry.password.data(),
                           strlen(entry.password.data()), false);
  }
  bool validate(const CredentialCapture& c) override {
    return c.kind() == LoginKind::Acquisition && !c.derived() && !c.secret().empty();
  }
  AuthResult restoreLogin(const CredentialCapture&) override {
    authenticated = true;
    return {AuthError::None, 1, 1, 0};
  }
  bool startCatalog(std::string_view) override {
    at = 0;
    return authenticated;
  }
  CatalogSource* catalogSource() override { return this; }
  CatalogStep next(CatalogRow& row) override {
    if (at == 3) return CatalogStep::End;
    row = {};
    strcpy(row.title.data(), at == 0 ? "First" : "Second");
    strcpy(row.authors[0].data(), "Fixture author");
    row.authorCount = 1;
    row.alias[0] = 'a' + at++;
    row.fileCount = 1;
    strcpy(row.files[0].format.data(), "epub");
    return CatalogStep::Record;
  }
  CatalogError error() const override { return CatalogError::None; }
  void cancel() override {}
  bool transfer(const CatalogRow&, uint8_t, int, const std::string&, std::atomic<uint64_t>& n) override {
    while (hold.load()) {
      if (cancelFlag && cancelFlag->load()) return false;
      usleep(1000);
    }
    n = 6;
    return true;
  }
};
static void number(std::vector<uint8_t>& b, uint64_t v, unsigned n) {
  while (n--) {
    b.push_back(v & 255);
    v >>= 8;
  }
}
static void text(std::vector<uint8_t>& b, std::string_view s) {
  number(b, s.size(), 2);
  b.insert(b.end(), s.begin(), s.end());
}
int main() {
  std::string pattern = std::string(getenv("HOME")) + "/booksync-review/reader-XXXXXX";
  char* dir = mkdtemp(pattern.data());
  assert(dir);
  std::string root(dir);
  assert(Storage.mount(dir));
  posix::Vault vault;
  assert(vault.open(dir, "fixture-reader"));
  int directory = open(dir, O_RDONLY | O_DIRECTORY);
  assert(directory >= 0);
  OtherAdapter adapter;
  std::atomic<bool> cancel{false};
  auto library = std::make_unique<posix::ReaderLibrary>(adapter, vault, directory, cancel);
  ipc::Endpoint endpoint({"/receipts", "/receipts.tmp", "/receipts.bak"}, "0.13.0-0.test.1", 9);
  assert(endpoint.recover());
  endpoint.extension(posix::ReaderCapabilities, posix::dispatchLibrary, static_cast<Library*>(library.get()));
  ipc::SocketServer server(endpoint);
  assert(server.start(dir));
  auto exchange = [&](ipc::Command command, std::vector<uint8_t> body) {
    std::thread worker([&] { assert(server.serveOnce(posix::monotonicMs64() + 2500)); });
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    assert(fd >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, (root + "/library.sock").c_str());
    assert(!connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)));
    ipc::Message hello;
    hello.command = ipc::Command::Hello;
    hello.request = 1;
    hello.deadline = posix::monotonicMs64() + 2000;
    hello.body = ipc::helloBody("0.13.0-0.test.1", 4);
    assert(ipc::send(fd, hello, hello.deadline));
    ipc::Message reply;
    assert(ipc::receive(fd, reply, hello.deadline) && reply.result == ipc::Result::Ok);
    ipc::Message request;
    request.command = command;
    request.request = 2;
    request.epoch = reply.epoch;
    request.deadline = hello.deadline;
    request.body = std::move(body);
    assert(ipc::send(fd, request, request.deadline));
    assert(ipc::receive(fd, reply, request.deadline));
    close(fd);
    worker.join();
    return reply;
  };
  auto status = exchange(ipc::Command::SignInStatus, {});
  assert(status.body == std::vector<uint8_t>({0, 0}));
  std::vector<uint8_t> credentials;
  text(credentials, "fixture");
  text(credentials, "fixture-user");
  text(credentials, "fixture-password");
  assert(exchange(ipc::Command::SignIn, std::move(credentials)).result == ipc::Result::Ok);
  status = exchange(ipc::Command::SignInStatus, {});
  assert(status.body == std::vector<uint8_t>({1, 1}));
  std::vector<uint8_t> query;
  number(query, 0, 4);
  number(query, 2, 2);
  text(query, "");
  auto result = exchange(ipc::Command::Query, query);
  assert(result.result == ipc::Result::Ok && result.body[0] == 2 && result.body[2] == 1);
  std::vector<uint8_t> key(result.body.begin() + 3, result.body.begin() + 11);
  assert(exchange(ipc::Command::Detail, key).result == ipc::Result::Ok);
  auto selection = key;
  selection.push_back(0);
  auto job = exchange(ipc::Command::Download, selection);
  assert(job.result == ipc::Result::Ok && job.body.size() == 8);
  status = exchange(ipc::Command::DownloadStatus, job.body);
  assert(status.body.size() == 27);
  for (unsigned i = 0; i < 100 && status.body[24] != static_cast<uint8_t>(DownloadState::Complete); ++i) {
    usleep(1000);
    status = exchange(ipc::Command::DownloadStatus, job.body);
  }
  assert(status.body[24] == static_cast<uint8_t>(DownloadState::Complete));
  assert(exchange(ipc::Command::Query, query).result == ipc::Result::Ok);
  assert(exchange(ipc::Command::Detail, key).result == ipc::Result::Unavailable);  // stale view fenced
  query.clear();
  number(query, 0, 4);
  number(query, 2, 2);
  text(query, "First");
  result = exchange(ipc::Command::Query, query);
  assert(result.body[0] == 1);
  // A slow second-backend transfer must leave IPC status/cancel responsive.
  key.assign(result.body.begin() + 3, result.body.begin() + 11);
  adapter.hold = true;
  adapter.cancelFlag = &cancel;
  selection = key;
  selection.push_back(0);
  job = exchange(ipc::Command::Download, selection);
  assert(job.result == ipc::Result::Ok);
  assert(exchange(ipc::Command::Query, query).result == ipc::Result::Unavailable);
  assert(exchange(ipc::Command::CancelDownload, job.body).result == ipc::Result::Ok);
  bool canceled = false;
  for (unsigned i = 0; i < 100; ++i) {
    status = exchange(ipc::Command::DownloadStatus, job.body);
    if (status.body[24] == static_cast<uint8_t>(DownloadState::Canceled)) {
      canceled = true;
      break;
    }
    usleep(1000);
  }
  assert(canceled);
  adapter.hold = false;
  library.reset();
  close(directory);
  std::filesystem::remove_all(root);
}
