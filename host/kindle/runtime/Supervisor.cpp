// SPDX-License-Identifier: GPL-3.0-or-later
#include "Supervisor.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "HalStorage.h"
namespace booksync::posix {
namespace {
volatile sig_atomic_t terminated = 0;
void stop(int) { terminated = 1; }
bool privateFile(const std::string& path, std::string& value) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) return false;
  struct stat st{};
  bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode & 077) && st.st_nlink == 1;
  char buffer[256];
  value.clear();
  value.reserve(4096);
  while (ok) {
    auto n = read(fd, buffer, sizeof(buffer));
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 || value.size() + size_t(n) > 4096) {
      ok = false;
      break;
    }
    if (!n) break;
    value.append(buffer, n);
  }
  return close(fd) == 0 && ok;
}
pid_t launch(const std::string& executable, const std::vector<std::string>& args, const std::string& config = {}) {
  // Arguments contain paths and fixed flags only. Node/login keys never enter argv.
  std::array<char*, 16> argv{};
  if (args.size() + 2 > argv.size()) return -1;
  argv[0] = const_cast<char*>(executable.c_str());
  for (size_t i = 0; i < args.size(); ++i) argv[i + 1] = const_cast<char*>(args[i].c_str());
  pid_t parent = getpid();
  pid_t pid = fork();
  if (pid != 0) return pid;
#ifdef __linux__
  if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent) _exit(126);
#else
  (void)parent;
#endif
  int null = open("/dev/null", O_RDWR | O_CLOEXEC);
  int input = config.empty() ? null : open(config.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (null < 0 || input < 0 || dup2(input, STDIN_FILENO) < 0 || dup2(null, STDOUT_FILENO) < 0 ||
      dup2(null, STDERR_FILENO) < 0)
    _exit(126);
  if (input > 2 && input != null) close(input);
  if (null > 2) close(null);
  execv(executable.c_str(), argv.data());
  _exit(127);
}
bool alive(pid_t& pid) {
  if (pid <= 0) return false;
  int status = 0;
  pid_t done = waitpid(pid, &status, WNOHANG);
  if (done == 0 || (done < 0 && errno == EINTR)) return true;
  pid = 0;
  return false;
}
void reap(pid_t& pid) {
  if (pid <= 0) return;
  kill(pid, SIGTERM);
  auto deadline = monotonicMs64() + 3000;
  while (alive(pid) && monotonicMs64() < deadline) poll(nullptr, 0, 25);
  if (pid > 0) {
    kill(pid, SIGKILL);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
    }
    pid = 0;
  }
}
bool wifiRoute() {
  // The reader owns Wi-Fi. Observe an existing non-loopback default route only;
  // never toggle a radio, add routes or assume a model-specific interface name.
  FILE* file = fopen("/proc/net/route", "r");
  if (!file) return false;
  char line[256];
  bool ready = false;
  while (fgets(line, sizeof(line), file)) {
    char iface[32], destination[16];
    unsigned flags = 0;
    if (sscanf(line, "%31s %15s %*s %x", iface, destination, &flags) == 3 && strcmp(iface, "lo") &&
        strcmp(destination, "00000000") == 0 && (flags & 1)) {
      ready = true;
      break;
    }
  }
  fclose(file);
  return ready;
}
}  // namespace
int idleCheck() {
  const char* configured = getenv("BOOKSYNC_PRIVATE_DIR");
  std::string state = configured ? configured : "/var/local/booksync";
  ProcessLock service, supervision;
  return service.acquire(state.c_str()) && supervision.acquire((state + "/supervision").c_str()) ? 0 : 3;
}
int supervise() { return superviseWithNetworkProbe(wifiRoute); }
int superviseWithNetworkProbe(bool (*networkReady)()) {
  umask(077);
  terminated = 0;
  signal(SIGTERM, stop);
  signal(SIGINT, stop);
  signal(SIGHUP, stop);
  signal(SIGPIPE, SIG_IGN);
  const char* configured = getenv("BOOKSYNC_PRIVATE_DIR");
  std::string state = configured ? configured : "/var/local/booksync";
  if (!HalStorage::validPath(state.c_str()) || state == "/mnt/us" || state.rfind("/mnt/us/", 0) == 0) return 3;
  ProcessLock lock;
  if (!lock.acquire((state + "/supervision").c_str())) return 3;
  std::string bundle;
  if (!privateFile(state + "/bundle.path", bundle) || bundle.empty() || bundle.back() != '\n') return 3;
  bundle.pop_back();
  if (!HalStorage::validPath(bundle.c_str()) || bundle.find('\n') != bundle.npos) return 3;
  // The shell launcher validates the complete bundle hashes before exec.
  std::string configuration;
  if (!privateFile(state + "/daemon.conf", configuration)) return 3;
  pid_t daemon = 0, tail = 0;
  uint64_t nextDaemon = 0, nextTail = 0;
  unsigned daemonFailures = 0, tailFailures = 0;
  while (!terminated) {
    pollfd lifetime{STDIN_FILENO, POLLIN | POLLHUP | POLLERR, 0};
    int result = poll(&lifetime, 1, 250);
    if (result < 0 && errno != EINTR) break;
    if (result > 0) {
      if (lifetime.revents & (POLLHUP | POLLERR | POLLNVAL)) break;
      if (lifetime.revents & POLLIN) {
        char ignored[64];
        if (read(STDIN_FILENO, ignored, sizeof(ignored)) <= 0) break;
      }
    }
    auto now = monotonicMs64();
    if (!alive(daemon) && now >= nextDaemon) {
      if (daemonFailures >= 6) break;
      daemon = launch(bundle + "/bin/booksyncd", {}, state + "/daemon.conf");
      nextDaemon = now + (uint64_t{1} << daemonFailures++) * 1000;
    }
    auto socketPath = state + "/tailscale/tailscaled.sock";
    struct stat control{};
    if (!lstat(socketPath.c_str(), &control) && S_ISSOCK(control.st_mode) && control.st_uid == geteuid())
      if (chmod(socketPath.c_str(), 0600)) break;
    if (!networkReady || !networkReady()) {
      reap(tail);
      tailFailures = 0;
      nextTail = now;
      continue;
    }
    if (!alive(tail) && now >= nextTail) {
      if (tailFailures >= 6) {
        reap(daemon);
        break;
      }
      tail = launch(bundle + "/bin/tailscaled", {"--tun=userspace-networking", "--statedir=" + state + "/tailscale",
                                                 "--state=" + state + "/tailscale/tailscaled.state",
                                                 "--socket=" + state + "/tailscale/tailscaled.sock",
                                                 "--socks5-server=127.0.0.1:1055", "--no-logs-no-support"});
      nextTail = now + (uint64_t{1} << tailFailures++) * 1000;
    }
  }
  reap(daemon);
  reap(tail);
  return 0;
}
}  // namespace booksync::posix
