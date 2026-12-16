// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cerrno>
#include <cstring>
#include <string>

#include "Tailnet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
extern "C" int __wrap_lwip_getaddrinfo(const char*, const char*, const addrinfo*, addrinfo**);
extern "C" int __wrap_lwip_connect(int, const sockaddr*, socklen_t);
static bool started = true, ready = true, peer = true, enabled = true, permitted = true;
static int waits = 0, demands = 0, ensures = 0, connects = 0;
static std::string resolved;
static bool preflightLookup = false, lookupOk = true, cancelPreflight = false;
static unsigned preflightWaits = 0, freed = 0;
static uint32_t answer = 0x64400001u;
static sockaddr_in replyAddress{};
static addrinfo reply{};
extern "C" bool tailnet_lwip_started() { return started; }
extern "C" bool tailnet_enabled() { return enabled; }
extern "C" void tailnet_log_emit(const char*, ...) {}
extern "C" bool tailnet_service_wait_permitted() { return permitted; }
extern "C" uint32_t tailnet_resolve(const char* name) { return ready && strcmp(name, "peer") == 0 ? 0x64400001u : 0; }
extern "C" bool tailnet_start_on_demand(const char*) {
  ++demands;
  return true;
}
extern "C" bool tailnet_wait_connected_for(const char*, uint32_t ms) {
  assert(ms == 30000);
  ++waits;
  return ready;
}
extern "C" bool tailnet_prepare_http_peer(uint32_t ip, uint32_t ms) {
  assert(ms == 30000);
  assert(ip == answer);
  ++preflightWaits;
  if (cancelPreflight) permitted = false;
  return ready && permitted;
}
extern "C" bool tailnet_ensure_peer(uint32_t, uint32_t ms) {
  assert(ms == 30000);
  ++ensures;
  return peer;
}
extern "C" int __real_lwip_getaddrinfo(const char* name, const char*, const addrinfo*, addrinfo** output) {
  resolved = name ? name : "";
  if (preflightLookup) {
    if (!lookupOk) return EAI_FAIL;
    replyAddress.sin_family = AF_INET;
    replyAddress.sin_addr.s_addr = htonl(answer);
    reply.ai_family = AF_INET;
    reply.ai_addr = reinterpret_cast<sockaddr*>(&replyAddress);
    reply.ai_addrlen = sizeof(replyAddress);
    *output = &reply;
    return 0;
  }
  return 27;
}
extern "C" void lwip_freeaddrinfo(addrinfo* value) {
  assert(value == &reply);
  ++freed;
}
extern "C" int __real_lwip_connect(int, const sockaddr*, socklen_t) {
  ++connects;
  return 31;
}
int main() {
  addrinfo hints{};
  auto lookup = [&](const char* name) { return __wrap_lwip_getaddrinfo(name, "443", &hints, nullptr); };
  started = false;
  assert(lookup("peer") == EAI_FAIL && demands == 0);
  started = true;
  assert(lookup("peer") == 27 && waits == 0 && resolved != "peer");
  ready = false;
  lookup("peer");
  assert(waits == 1 && demands == 1 && resolved == "peer");
  lookup("PEER.tail.ts.net.");
  assert(waits == 2);
  lookup("public.example.invalid");
  assert(waits == 2);
  hints.ai_flags = AI_NUMERICHOST;
  lookup("peer");
  assert(waits == 2);
  hints.ai_flags = 0;
  hints.ai_family = AF_INET6;
  lookup("peer");
  assert(waits == 2);
  hints.ai_family = AF_INET;
  lookup(nullptr);
  assert(waits == 2);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  assert(__wrap_lwip_connect(1, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == -1);
  assert(errno == EHOSTUNREACH && connects == 0);
  address.sin_addr.s_addr = htonl(0x64400001u);
  peer = false;
  assert(__wrap_lwip_connect(1, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == -1 && ensures == 1);
  // A job still holding the network saw an unreachable server: counted for the UI.
  assert(errno == EHOSTUNREACH && tailnet_unreachable_count() == 1);
  // A canceled job also ends the wait; that is not an unreachable server.
  permitted = false;
  assert(__wrap_lwip_connect(1, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == -1 && ensures == 2);
  assert(tailnet_unreachable_count() == 1);
  permitted = true;
  peer = true;
  assert(__wrap_lwip_connect(1, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 31 && connects == 1);
  enabled = false;
  peer = false;
  assert(__wrap_lwip_connect(1, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 31 && ensures == 3);
  enabled = preflightLookup = true;
  ready = false;
  const auto unreachable = tailnet_unreachable_count();
  assert(!tailnet_prepare_http("https://fixture.example:443/api/v1"));
  assert(resolved == "fixture.example" && preflightWaits == 1 && freed == 1);
  assert(tailnet_unreachable_count() == unreachable + 1);
  ready = true;
  assert(tailnet_prepare_http("HTTPS://fixture.example:443/api/v1"));
  assert(preflightWaits == 2 && freed == 2);
  // A public server must not depend on an unrelated tailnet session.
  answer = 0xc0000201u;
  ready = false;
  assert(tailnet_prepare_http("fixture.example"));
  assert(preflightWaits == 2 && freed == 3);
  assert(tailnet_prepare_http("http://[::1]:8080"));
  assert(resolved == "::1" && preflightWaits == 2 && freed == 4);
  answer = 0x64400001u;
  ready = cancelPreflight = true;
  assert(!tailnet_prepare_http("https://fixture.example"));
  assert(tailnet_unreachable_count() == unreachable + 1 && freed == 5);
  permitted = true;
  assert(!tailnet_prepare_http("https://"));
  assert(!tailnet_prepare_http("ftp://fixture.example"));
  assert(!tailnet_prepare_http("https://fixture.example/forbidden?query"));
  assert(!tailnet_prepare_http("https://fixture.example\n"));
  lookupOk = false;
  assert(!tailnet_prepare_http("https://fixture.example"));
  assert(freed == 5);
  enabled = false;
  assert(tailnet_prepare_http("https://fixture.example"));
}
