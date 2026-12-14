// SPDX-License-Identifier: GPL-3.0-or-later
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <wolfssl/wolfcrypt/md5.h>

#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include "Bridge.h"
using namespace booksync;
namespace fs = std::filesystem;
namespace {
constexpr const char* Content = "synthetic EPUB content for the native reader fixture";
std::string md5(std::string_view input) {
  wc_Md5 context{};
  uint8_t digest[16];
  assert(!wc_InitMd5(&context));
  assert(!wc_Md5Update(&context, reinterpret_cast<const uint8_t*>(input.data()), input.size()));
  assert(!wc_Md5Final(&context, digest));
  wc_Md5Free(&context);
  char out[33]{};
  for (unsigned i = 0; i < 16; ++i) snprintf(out + 2 * i, 3, "%02x", digest[i]);
  return out;
}
class OtherAdapter final : public posix::ReaderAdapter, public CatalogSource {
 public:
  bool authenticated = false, online = true, uncertain = false;
  unsigned at = 0, writes = 0;
  posix::ProgressPoint remote{};
  Capabilities capabilities() const override {
    Capabilities c;
    c.catalog = c.delivery = true;
    return c;
  }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  std::string_view authority() const override { return "fixture-reader-adapter-v1"; }
  QueryFields catalogQueryFields() const override { return queryField(QueryField::Series); }
  bool prepare(AccountEntry& entry, CredentialCapture& capture) override {
    return capture.capture(LoginKind::Acquisition, entry.server.data(), entry.user.data(), entry.password.data(),
                           strlen(entry.password.data()));
  }
  bool validate(const CredentialCapture& capture) override { return capture.ready(); }
  AuthResult restoreLogin(const CredentialCapture&) override {
    authenticated = true;
    return {AuthError::None, 1, 1, 0};
  }
  void clearLogin() override { authenticated = false; }
  bool startCatalog(std::string_view) override {
    at = 0;
    return online && authenticated;
  }
  CatalogSource* catalogSource() override { return this; }
  CatalogStep next(CatalogRow& row) override {
    if (at == 3) return CatalogStep::End;
    row = {};
    strcpy(row.title.data(), at == 0 ? "First \"book\"" : "Second book");
    strcpy(row.authors[0].data(), "Fixture author");
    row.authorCount = 1;
    row.alias[0] = 'a' + at++;
    row.reading = CatalogReading::InProgress;
    row.fractionKnown = true;
    row.fraction = .25;
    row.fileCount = row.formatCount = 1;
    strcpy(row.formats[0].data(), "epub");
    strcpy(row.files[0].format.data(), "epub");
    row.files[0].sizeKnown = true;
    row.files[0].bytes = strlen(Content);
    strcpy(row.files[0].digest.data(), md5(Content).c_str());
    return CatalogStep::Record;
  }
  CatalogError error() const override { return CatalogError::None; }
  void cancel() override {}
  bool transfer(const CatalogRow&, uint8_t, int directory, const std::string& leaf,
                std::atomic<uint64_t>& received) override {
    int fd = openat(directory, leaf.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    bool ok = write(fd, Content, strlen(Content)) == ssize_t(strlen(Content)) && !fsync(fd);
    if (close(fd)) ok = false;
    received = strlen(Content);
    return ok;
  }
  posix::ProgressExchange progress(const SyncWriterToken&, std::string_view, posix::ProgressPoint& value, bool write,
                                   bool reconcile) override {
    if (!online) return write ? posix::ProgressExchange::NotCommitted : posix::ProgressExchange::Unavailable;
    if (!write) {
      value = remote;
      return posix::ProgressExchange::Confirmed;
    }
    if (reconcile || uncertain) return posix::ProgressExchange::Uncertain;
    ++writes;
    remote = value;
    return posix::ProgressExchange::Confirmed;
  }
};
std::string field(std::string_view result, std::string_view name) {
  std::string needle = "[\"" + std::string(name) + "\"]=\"";
  auto at = result.find(needle);
  assert(at != result.npos);
  at += needle.size();
  auto end = result.find('"', at);
  assert(end != result.npos);
  return std::string(result.substr(at, end - at));
}
}  // namespace
int main(int argc, char** argv) {
  fs::path fixtures = argc == 3 && std::string_view(argv[1]) == "--fixtures" ? argv[2] : "";
  auto base = fs::canonical("/tmp").string() + "/booksync-library-XXXXXX";
  assert(mkdtemp(base.data()));
  assert(Storage.mount(base.c_str()));
  posix::Vault vault;
  assert(vault.open(base.c_str(), "synthetic-reader"));
  int directory = open(base.c_str(), O_RDONLY | O_DIRECTORY);
  assert(directory >= 0);
  OtherAdapter adapter;
  std::atomic<bool> cancel{false};
  auto library = std::make_unique<posix::ReaderLibrary>(adapter, vault, directory, cancel);
  library->managedRoot(base);
  auto bridge = std::make_unique<posix::Bridge>(*library);
  assert(bridge->recover());
  posix::wire::Value json;
  std::vector<uint8_t> response;
  unsigned tested = 0;
  auto exchange = [&](std::string name, std::string request, bool isRead = false) {
    assert(bridge->exchange(request, response));
    std::string literal;
    if (isRead) {
      assert(response.size() >= 6 && response[0] == 1 && response[1] == 0);
      uint32_t count = 0;
      for (unsigned i = 0; i < 4; ++i) count |= uint32_t(response[2 + i]) << (8 * i);
      assert(count + 6 == response.size());
      literal.assign(response.begin() + 6, response.end());
    } else
      literal.assign(response.begin(), response.end());
    if (!fixtures.empty()) {
      fs::create_directories(fixtures);
      std::ofstream(fixtures / (name + ".request.json")) << request << '\n';
      std::ofstream(fixtures / (name + ".lua")) << literal << '\n';
      std::ofstream out(fixtures / (name + ".response.bin"), std::ios::binary);
      out.write(reinterpret_cast<const char*>(response.data()), response.size());
    }
    ++tested;
    return literal;
  };
  auto read = [&](std::string op, std::string args = "") {
    return exchange(
        "read-" + op,
        "{\"kind\":\"read\",\"requests\":[{\"op\":\"" + op + "\",\"limit\":12,\"bytes\":16384" + args + "}]}", true);
  };
  auto command = [&](std::string op, std::string args = "{}", std::string name = "") {
    return exchange(name.empty() ? "command-" + op : name,
                    "{\"kind\":\"command\",\"op\":\"" + op + "\",\"args\":" + args + "}");
  };
  // Real Bridge/Tailnet/Value path against a protected synthetic local API.
  // No daemon response is hand-authored here: only the upstream API is fake.
  auto network = [&](std::string op, std::string name) {
    return exchange(name, "{\"kind\":\"command\",\"owner\":\"device-local\",\"op\":\"" + op +
                              "\",\"args\":{}}");
  };
  assert(network("network.pair", "network-pair-unavailable") == "{[\"error\"]=\"unavailable\"}");
  assert(!mkdir((base + "/tailscale").c_str(), 0700));
  auto controlPath = base + "/tailscale/tailscaled.sock";
  int controlFd = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(controlFd >= 0);
  sockaddr_un controlAddress{};
  controlAddress.sun_family = AF_UNIX;
  assert(controlPath.size() < sizeof(controlAddress.sun_path));
  strcpy(controlAddress.sun_path, controlPath.c_str());
  assert(!bind(controlFd, reinterpret_cast<sockaddr*>(&controlAddress), sizeof(controlAddress)));
  assert(!chmod(controlPath.c_str(), 0600));
  assert(!listen(controlFd, 4));
  std::thread localApi([&] {
    static constexpr const char* requests[] = {
        "GET /localapi/v0/status?peers=false ", "POST /localapi/v0/start ", "PATCH /localapi/v0/prefs ",
        "POST /localapi/v0/login-interactive ", "GET /localapi/v0/status?peers=false ",
        "GET /localapi/v0/status?peers=false "};
    for (unsigned i = 0; i < 6; ++i) {
      int fd = accept(controlFd, nullptr, nullptr);
      assert(fd >= 0);
      std::string request;
      char c;
      while (request.size() < 4096 && request.find("\r\n\r\n") == request.npos) {
        assert(::read(fd, &c, 1) == 1);
        request += c;
      }
      assert(request.find(requests[i]) == 0);
      auto marker = request.find("Content-Length: ");
      assert(marker != request.npos);
      auto count = std::stoul(request.substr(marker + 16));
      std::string body(count, '\0');
      for (size_t at = 0; at < count;) {
        auto n = ::read(fd, body.data() + at, count - at);
        assert(n > 0);
        at += n;
      }
      std::string payload = "{}";
      if (i == 0 || i == 4)
        payload = R"({"BackendState":"NeedsLogin",
"AuthURL":"https://login.tailscale.com/a/synthetic-fixture","TailscaleIPs":["SENSITIVE-FIXTURE"]})";
      if (i == 5)
        payload = R"({"BackendState":"Running",
"AuthURL":"https://login.tailscale.com/a/synthetic-fixture","TailscaleIPs":["SENSITIVE-FIXTURE"]})";
      auto reply = "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(payload.size()) + "\r\n\r\n" + payload;
      for (size_t at = 0; at < reply.size();) {
        auto n = write(fd, reply.data() + at, reply.size() - at);
        assert(n > 0);
        at += n;
      }
      close(fd);
    }
  });
  bridge->privateDirectory(base);
  assert(network("network.status", "network-status-unpaired") == "{[\"state\"]=\"NeedsLogin\"}");
  auto challenge = network("network.pair", "network-pair-challenge-synthetic");
  assert(challenge.find("[\"login_url\"]=\"https://login.tailscale.com/a/synthetic-fixture\"") != challenge.npos);
  assert(challenge.find("SENSITIVE-FIXTURE") == challenge.npos);
  assert(network("network.status", "network-status-connected") == "{[\"state\"]=\"Running\"}");
  localApi.join();
  close(controlFd);
  fs::remove(controlPath);
  auto quoted = [&](std::string_view value) {
    json.clear();
    auto n = json.text(value);
    std::string out;
    assert(json.encode(n, out, false));
    return out;
  };
  assert(exchange("state-signed-out", "{\"kind\":\"state\"}").find("[\"signedIn\"]=false") != std::string::npos);
  assert(command("login.save",
                 "{\"kind\":\"sync\",\"server\":\"synthetic-service\",\"username\":\"fixture\",\"password\":\"transient-fixture\"}")
             .find("[\"available\"]=true") != std::string::npos);
  auto state = exchange("state-signed-in", "{\"kind\":\"state\"}");
  auto owner = field(state, "owner");
  auto control = [&](std::string action) {
    return command("catalog.control", "{\"owner\":" + quoted(owner) + ",\"action\":\"" + action + "\",\"manual\":true}",
                   "control-" + action);
  };
  assert(control("full").find("[\"why\"]=\"finished\"") != std::string::npos);
  auto window = read("window");
  assert(window.find("First \\\"book\\\"") != std::string::npos);
  auto key = field(window, "key");
  assert(read("window", ",\"query\":{\"text\":\"First\"}").find("[\"total\"]=1") != std::string::npos);
  assert(
      read("window", ",\"source\":\"search\",\"query\":{\"q\":\"First\",\"sort\":\"match\"}").find("[\"total\"]=1") !=
      std::string::npos);
  read("connector.home",
       ",\"shelves\":[{\"slot\":\"main\",\"selection\":{\"status\":\"reading\"}}],\"names\":[\"authors\",\"series\"]");
  for (auto op : {"account.state", "capabilities", "library.summary", "counts", "sources", "catalog.state",
                  "connector.root", "connector.home", "local.light", "device.clock", "battery"})
    read(op);
  read("connector.catalog", ",\"view\":\"books\"");
  for (auto op : {"book", "progress", "status"})
    assert(read(op, ",\"key\":" + quoted(key)).find("error") == std::string::npos);
  auto action = [&](std::string op, std::string extra = "") {
    return command("catalog.action", "{\"owner\":" + quoted(owner) + ",\"action\":\"" + op + "\"" + extra + "}",
                   "action-" + op);
  };
  action("initialize");
  auto options = action("download.prepare", ",\"key\":" + quoted(key));
  auto reference = field(options, "file_reference"), variant = field(options, "variant"),
       destination = field(options, "destination");
  auto job =
      action("download.start", ",\"key\":" + quoted(key) + ",\"file_reference\":" + quoted(reference) +
                                   ",\"variant\":" + quoted(variant) + ",\"destination\":" + quoted(destination));
  auto id = field(job, "id");
  assert(library->waitDownload());
  assert(action("download.status", ",\"id\":" + quoted(id)).find("[\"state\"]=\"complete\"") != std::string::npos);
  action("download.cancel", ",\"id\":" + quoted(id));
  action("download.resume", ",\"id\":" + quoted(id));
  read("reader", ",\"path\":" + quoted(destination));
  assert(action("local.observe", ",\"reference\":" + quoted(key) + ",\"path\":" + quoted(destination) +
                                     ",\"document\":" + quoted(md5(Content)))
             .find("[\"ok\"]=true") != std::string::npos);
  command("catalog.window", "{\"page\":1,\"limit\":2}");
  auto directChoice = action("download.prepare", ",\"key\":" + quoted(key));
  auto directDestination = field(directChoice, "destination");
  assert(command("downloads.start", "{\"key\":" + quoted(key) + ",\"destination\":" + quoted(directDestination) + "}")
             .find("[\"local_path\"]") != std::string::npos);
  auto finalChoice = action("download.prepare", ",\"key\":" + quoted(key));
  assert(action("finish.download", ",\"key\":" + quoted(key) +
                                       ",\"file_reference\":" + quoted(field(finalChoice, "file_reference")) +
                                       ",\"variant\":" + quoted(field(finalChoice, "variant")) +
                                       ",\"destination\":" + quoted(field(finalChoice, "destination")))
             .find("[\"local_path\"]") != std::string::npos);
  assert(read("window", ",\"query\":{\"where\":\"on-device\"}").find("[\"total\"]=1") != std::string::npos);
  assert(read("reader", ",\"path\":" + quoted(destination)).find(destination) != std::string::npos);
  auto document = md5(Content);
  command("sync.activate", "{\"quiesced\":true,\"epoch\":\"fixture-reader-epoch\"}");
  adapter.online = false;
  auto capture = "{\"document\":" + quoted(document) + ",\"path\":" + quoted(destination) +
                 ",\"position\":\"/body/DocFragment[1]/body/"
                 "p[3].0\",\"percentage\":0.4,\"captured_at\":1700000000,\"online\":false,\"moment\":\"close\"}";
  auto queued = command("sync.capture", capture);
  assert(queued.find("[\"queued\"]=true") != std::string::npos);
  assert(command("sync.capture", capture, "capture-duplicate").find("[\"queued\"]=true") != std::string::npos);
  auto retained = command("sync.drain", "{\"online\":false}", "drain-offline");
  assert(retained.find("[\"remaining\"]=1") != std::string::npos);
  // Crash/recover after confirmed transport checkpoint but before policy/ACK.
  adapter.online = true;
  bridge->reconnect();
  assert(adapter.writes == 1);
  // Destroy/recover the real owner and journal before local acknowledgement.
  bridge.reset();
  bridge = std::make_unique<posix::Bridge>(*library);
  assert(bridge->recover());
  command("sync.activate", "{\"quiesced\":true,\"epoch\":\"fixture-reader-restarted\"}");
  adapter.online = true;
  auto drained = command("sync.drain");
  assert(drained.find("[\"remaining\"]=0") != std::string::npos);
  assert(adapter.writes == 1);
  assert(adapter.remote.position == "/body/DocFragment[1]/body/p[3].0");
  auto syncArgs = "{\"document\":" + quoted(document) + ",\"path\":" + quoted(destination) + "}";
  command("sync.read", syncArgs);
  auto pulled = command("sync.pull", syncArgs);
  auto syncToken = field(pulled, "token");
  command("sync.decide", "{\"document\":" + quoted(document) + ",\"path\":" + quoted(destination) +
                             ",\"token\":" + quoted(syncToken) +
                             ",\"page\":1,\"remote_page\":2,\"tolerance\":0,\"moment\":\"reading\"}");
  command("sync.answer", "{\"document\":" + quoted(document) + ",\"path\":" + quoted(destination) +
                             ",\"token\":" + quoted(syncToken) + ",\"yes\":false}");
  command("sync.verify.next", syncArgs);
  command("sync.verify.result", syncArgs);
  auto written =
      command("sync.write", "{\"document\":" + quoted(document) +
                                ",\"percentage\":0.6,\"position\":\"native-locator-2\",\"captured_at\":1700000001}");
  assert(written.find("[\"error\"]") == std::string::npos);
  command("sync.override", capture);
  adapter.uncertain = true;
  command("sync.drain", "{}", "drain-uncertain");
  unsigned writes = adapter.writes;
  command("sync.drain", "{}", "drain-reconcile");
  assert(adapter.writes == writes);
  control("stop");
  control("resume");
  control("refresh");
  assert(read("cover").find("[\"error\"]=\"unsupported\"") != std::string::npos);
  assert(command("storage.remove").find("[\"error\"]=\"unsupported\"") != std::string::npos);
  if (!fixtures.empty()) {
    const char* contract = getenv("BOOKSYNC_KINDLE_CONTRACT");
    assert(contract);
    std::ifstream inventory(contract);
    assert(inventory);
    std::string line, section;
    while (std::getline(inventory, line)) {
      if (line.rfind("## Exact", 0) == 0) break;
      if (line.rfind("### ", 0) == 0) {
        section = line.substr(4);
        continue;
      }
      if (line.find("| LATER |") == std::string::npos) continue;
      auto first = line.find('`'), last = line.find('`', first + 1);
      assert(first != line.npos && last != line.npos);
      auto op = line.substr(first + 1, last - first - 1);
      std::string result;
      if (section == "read")
        result = read(op);
      else if (section == "catalog.action")
        result = action(op);
      else if (section == "catalog.control")
        result = control(op);
      else
        result = command(op, "{}", "later-" + section + "-" + op);
      assert(result.find("[\"error\"]=\"unsupported\"") != std::string::npos);
    }
  }
  // Parser rejects ambiguous/oversized/malformed envelopes before any mutation.
  assert(!bridge->exchange("{\"kind\":\"state\",\"kind\":\"command\"}", response));
  assert(!bridge->exchange(std::string(8193, 'x'), response));
  assert(!bridge->exchange("{\"kind\":\"state\",\"x\":01}", response));
  command("login.save",
          "{\"kind\":\"sync\",\"server\":\"synthetic-service\",\"username\":\"second-fixture\",\"password\":\"transient-fixture\"}",
          "account-switch");
  command("sync.activate", "{\"quiesced\":true,\"epoch\":\"second-reader-owner\"}", "activate-switched-owner");
  command("sync.pull", syncArgs, "pull-switched-owner");
  auto rejected = command("sync.answer",
                          "{\"document\":" + quoted(document) + ",\"path\":" + quoted(destination) +
                              ",\"token\":" + quoted(syncToken) + ",\"yes\":true}",
                          "answer-wrong-owner");
  assert(rejected.find("[\"stale\"]=true") != std::string::npos);
  command("login.remove", "{\"kind\":\"sync\"}");
  assert(library->owner().empty());
  bridge.reset();
  library.reset();
  close(directory);
  fs::remove_all(base);
  printf("Library/progress contract scenarios: %u\n", tested);
}
