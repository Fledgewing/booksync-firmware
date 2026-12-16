// Tailnet names and addresses for the whole firmware, without MagicDNS.
//
// Every resolver path in CrossInk ends in lwip_getaddrinfo(), and every TCP
// client in lwip_connect(): Arduino's NetworkClient and HTTPClient, the wolfSSL
// SecureHttpClient, and esp-tls (esp_http_client: OTA and downloads).
// tailnet_build.py links with --wrap for both, so callers in the prebuilt
// libraries land here.
//
// Names: a peer MicroLink knows ("peer", "peer.<tail>.ts.net") is
// answered by passing its 100.x address to the real lwip_getaddrinfo as a
// numeric host, which builds (and lwip_freeaddrinfo later frees) the result the
// usual way. Anything else goes to DNS untouched.
//
// Timing: CrossInk starts network work (a library sync) the moment WiFi has
// an address, while the tailnet needs a few seconds more. Lookups, and connects
// to tailnet addresses, wait for it while it is starting (up to WAIT_MS).
//
// Large tailnets: MicroLink tracks a limited number of peers. A connect to a
// tailnet address it is not tracking pins that address as its priority peer
// and restarts it, so the server is added (see tailnet_ensure_peer).
#include <errno.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <atomic>

#include "Tailnet.h"
#include "TailnetNetPhase.h"

namespace {
constexpr uint32_t WAIT_MS = 30000;

// Names worth waiting for: single-label names ("peer") and MagicDNS names
// ("peer.<tail>.ts.net"). Public names (api.github.com, and MicroLink's
// own controlplane.tailscale.com and DERP lookups) never wait.
bool mayBeTailnetName(const char* name) {
  const size_t n = strlen(name);
  const size_t m = n && name[n - 1] == '.' ? n - 1 : n;  // ignore a trailing dot
  if (!memchr(name, '.', m)) return true;
  static constexpr char kSuffix[] = ".ts.net";
  constexpr size_t k = sizeof(kSuffix) - 1;
  return m > k && strncasecmp(name + m - k, kSuffix, k) == 0;
}

// Tailscale's IPv4 range, 100.64.0.0/10 (host byte order).
bool isTailnetAddr(uint32_t ip) { return (ip & 0xFFC00000u) == 0x64400000u; }
}  // namespace

extern "C" int __real_lwip_getaddrinfo(const char* nodename, const char* servname, const struct addrinfo* hints,
                                       struct addrinfo** res);
extern "C" int __real_lwip_connect(int s, const struct sockaddr* name, socklen_t namelen);
extern "C" bool tailnet_lwip_started(void);  // TailnetLwipLock.c

extern "C" int __wrap_lwip_getaddrinfo(const char* nodename, const char* servname, const struct addrinfo* hints,
                                       struct addrinfo** res) {
  // No TCP/IP stack yet (Wi-Fi never started this boot): the real lookup would assert on the core
  // lock (TailnetLwipLock.c). It fails like a lookup with Wi-Fi down.
  if (!tailnet_lwip_started()) {
    tailnet_log_emit("tailnet: network operation\n");
    return EAI_FAIL;
  }
  const bool v4_ok = !hints || hints->ai_family == AF_UNSPEC || hints->ai_family == AF_INET;
  const bool numeric_only = hints && (hints->ai_flags & AI_NUMERICHOST);
  ip4_addr_t probe;
  if (nodename && v4_ok && !numeric_only && !ip4addr_aton(nodename, &probe)) {
    uint32_t ip = tailnet_resolve(nodename);
    if (!ip && mayBeTailnetName(nodename)) {
      tailnet_start_on_demand("name resolution");  // lite builds: a boot that starts Tailscale only when needed
      if (tailnet_wait_connected_for("name resolution", WAIT_MS)) ip = tailnet_resolve(nodename);
    }
    if (ip) {
      char lit[16];
      snprintf(lit, sizeof(lit), "%u.%u.%u.%u", (unsigned)(ip >> 24) & 0xff, (unsigned)(ip >> 16) & 0xff,
               (unsigned)(ip >> 8) & 0xff, (unsigned)ip & 0xff);
      return __real_lwip_getaddrinfo(lit, servname, hints, res);
    }
  }
  return __real_lwip_getaddrinfo(nodename, servname, hints, res);
}

namespace {
// tailnet_connect_count(): the task counted, and its connects so far.
std::atomic<TaskHandle_t> s_counted_task{nullptr};
std::atomic<uint32_t> s_counted_connects{0};
}  // namespace

static std::atomic<uint32_t> s_unreachable{0};
extern "C" uint32_t tailnet_unreachable_count(void) { return s_unreachable.load(); }

extern "C" uint32_t tailnet_connect_count(void) {
  TaskHandle_t expected = nullptr;
  s_counted_task.compare_exchange_strong(expected, xTaskGetCurrentTaskHandle());
  return s_counted_connects.load();
}

extern "C" __attribute__((noinline)) bool tailnet_prepare_http(const char* origin) {
  if (!origin || !*origin || !tailnet_service_wait_permitted()) return false;
  if (!tailnet_enabled()) return true;
  const size_t length = strnlen(origin, 1025);
  if (length == 1025 || strpbrk(origin, "?#@")) return false;
  for (size_t i = 0; i < length; ++i)
    if (uint8_t(origin[i]) <= 32 || uint8_t(origin[i]) == 127) return false;
  const char* first = origin;
  if (const auto* scheme = strstr(origin, "://")) {
    const size_t size = scheme - origin;
    if (!((size == 4 && !strncasecmp(origin, "http", 4)) || (size == 5 && !strncasecmp(origin, "https", 5))))
      return false;
    first = scheme + 3;
  }
  const char* end;
  if (*first == '[') {
    ++first;
    end = strchr(first, ']');
    if (!end || (end[1] && end[1] != ':' && end[1] != '/')) return false;
  } else
    end = first + strcspn(first, ":/");
  // Bounded worker-stack hostname, retired before any HTTP/TLS call. Avoid a
  // permanent 256-byte owner or a new heap allocation during control startup.
  char host[256];
  const size_t size = end - first;
  if (!size || size >= sizeof(host)) return false;
  memcpy(host, first, size);
  host[size] = 0;
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (strchr(host, ':')) hints.ai_flags = AI_NUMERICHOST;  // IPv6 literals are not single-label tailnet names.
  addrinfo* addresses = nullptr;
  const int status = __wrap_lwip_getaddrinfo(host, nullptr, &hints, &addresses);
  const bool resolved = !status && addresses;
  uint32_t peer = 0;
  for (const auto* address = addresses; address; address = address->ai_next) {
    if (address->ai_family != AF_INET || !address->ai_addr || address->ai_addrlen < sizeof(sockaddr_in)) continue;
    const auto* v4 = reinterpret_cast<const sockaddr_in*>(address->ai_addr);
    const auto ip = lwip_ntohl(v4->sin_addr.s_addr);
    if (isTailnetAddr(ip)) {
      peer = ip;
      break;
    }
  }
  // getaddrinfo owns this bounded DNS result; return it before HTTP allocates.
  if (addresses) lwip_freeaddrinfo(addresses);
  if (!resolved || !tailnet_service_wait_permitted()) return false;
  if (!peer) return true;
  tailnet_start_on_demand("HTTP preflight");
  if (tailnet_prepare_http_peer(peer, WAIT_MS)) return true;
  if (tailnet_service_wait_permitted()) s_unreachable.fetch_add(1);
  return false;
}

extern "C" int __wrap_lwip_connect(int s, const struct sockaddr* name, socklen_t namelen) {
  if (s_counted_task.load() == xTaskGetCurrentTaskHandle()) s_counted_connects.fetch_add(1);
  if (name && name->sa_family == AF_INET && namelen >= sizeof(struct sockaddr_in) &&
      reinterpret_cast<const struct sockaddr_in*>(name)->sin_addr.s_addr == 0) {
    // 0.0.0.0: the name did not resolve (e.g. the network was turned off).
    // lwIP would wait out the whole connect timeout (~14 s) for nothing.
    tailnet_log_emit("W (%lu) tailnet: connect 0.0.0.0 refused at once (name not resolved)\n",
                     (unsigned long)esp_log_timestamp());
    errno = EHOSTUNREACH;
    return -1;
  }
  if (name && name->sa_family == AF_INET && namelen >= sizeof(struct sockaddr_in) && tailnet_enabled()) {
    const auto* sin = reinterpret_cast<const struct sockaddr_in*>(name);
    const uint32_t ip = lwip_ntohl(sin->sin_addr.s_addr);
    // Every outgoing connection is logged for Settings > Tailscale >
    // Diagnostics: it shows whether a server name resolved to its tailnet
    // address at all.
    tailnet_log_emit("tailnet: network operation\n");
    if (isTailnetAddr(ip) && !tailnet_ensure_peer(ip, WAIT_MS)) {
      // Connected but not a peer (MicroLink would drop the packets), or
      // Tailscale is not up in this boot (the packets would go out over WiFi
      // to nowhere): the caller would wait out its whole timeout. Fail now.
      errno = EHOSTUNREACH;
      // A cancel also ends the wait; only a job still holding the network
      // saw a server that did not answer. No address in the line (private).
      if (tailnet_service_wait_permitted()) {
        s_unreachable.fetch_add(1);
        tailnet_log_emit("E (%lu) tailnet: server not reachable over Tailscale (no WireGuard session)\n",
                         (unsigned long)esp_log_timestamp());
      }
      return -1;
    }
  }
  return __real_lwip_connect(s, name, namelen);
}
