// SPDX-License-Identifier: GPL-3.0-or-later
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cassert>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

#include "Tailnet.h"
using namespace booksync::posix;
int main() {
  auto root = std::filesystem::canonical("/tmp").string() + "/booksync-tailnet-XXXXXX";
  assert(mkdtemp(root.data()));
  assert(mkdir((root + "/tailscale").c_str(), 0700) == 0);
  auto path = root + "/tailscale/tailscaled.sock";
  int listener = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(listener >= 0);
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  assert(path.size() < sizeof(address.sun_path));
  strcpy(address.sun_path, path.c_str());
  assert(!bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)));
  assert(!chmod(path.c_str(), 0600));
  assert(!listen(listener, 4));
  std::thread server([&] {
    for (unsigned i = 0; i < 6; ++i) {
      int fd = accept(listener, nullptr, nullptr);
      assert(fd >= 0);
      std::string request;
      char c;
      while (request.size() < 4096 && request.find("\r\n\r\n") == request.npos) {
        assert(read(fd, &c, 1) == 1);
        request += c;
      }
      auto marker = request.find("Content-Length: ");
      assert(marker != request.npos);
      auto count = std::stoul(request.substr(marker + 16));
      std::string body(count, '\0');
      for (size_t at = 0; at < count;) {
        auto n = read(fd, body.data() + at, count - at);
        assert(n > 0);
        at += n;
      }
      bool status = request.find("GET /localapi/v0/status?peers=false ") != request.npos;
      if (request.find("PATCH ") == 0) {
        assert(body.find("\"CorpDNS\":false") != body.npos);
        assert(body.find("\"RunSSH\":false") != body.npos);
      }
      auto payload =
          status ? std::string("{\"BackendState\":\"NeedsLogin\",\"AuthURL\":\"") +
                       (i >= 5 ? "https://fixture.invalid/denied" : "https://login.tailscale.com/a/synthetic-fixture") +
                       "\",\"TailscaleIPs\":[\"SENSITIVE-FIXTURE\"]}"
                 : "{}";
      auto response = "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(payload.size()) + "\r\n\r\n" + payload;
      for (size_t at = 0; at < response.size();) {
        auto n = write(fd, response.data() + at, response.size() - at);
        assert(n > 0);
        at += n;
      }
      close(fd);
    }
  });
  auto client = std::make_unique<Tailnet>();
  client->configure(root);
  auto out = std::make_unique<wire::Value>();
  std::string literal;
  auto paired = client->command("network.pair", *out);
  assert(out->encode(paired, literal));
  assert(literal.find("login_url") != literal.npos && literal.find("SENSITIVE-FIXTURE") == literal.npos);
  out->clear();
  auto status = client->command("network.status", *out);
  assert(out->encode(status, literal));
  assert(literal.find("login_url") == literal.npos && literal.find("SENSITIVE-FIXTURE") == literal.npos);
  out->clear();
  auto denied = client->command("network.pair", *out);
  assert(out->encode(denied, literal));
  assert(literal == "{[\"error\"]=\"invalid\"}");
  server.join();
  assert(!chmod(path.c_str(), 0666));
  out->clear();
  auto unsafe = client->command("network.status", *out);
  assert(out->encode(unsafe, literal));
  assert(literal == "{[\"error\"]=\"unavailable\"}");
  close(listener);
  std::filesystem::remove_all(root);
}
