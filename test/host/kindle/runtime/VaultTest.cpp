#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Vault.h"
using booksync::posix::Vault;
int main() {
  // Host tests intentionally use the process stack; not firmware task stacks.
  std::string pattern = std::string(getenv("HOME")) + "/booksync-review/vault-XXXXXX";
  char* dir = mkdtemp(pattern.data());
  assert(dir);
  const std::string path(dir);
  std::array<uint8_t, 100> output{};
  size_t n = 0;
  const std::array<uint8_t, 4> secret{1, 2, 3, 4};
  std::array<char,65> deviceId{};
  {
    Vault vault;
    assert(vault.open(dir, "synthetic-device-a"));
    assert(vault.installationId(deviceId) && strlen(deviceId.data())==64);
    assert(vault.save("sync/account-a/v1", secret));
    assert(vault.load("sync/account-a/v1", output, n) && n == 4 && output[3] == 4);
    assert(!vault.load("sync/account-b/v1", output, n) && n == 0 && output[0] == 0);
  }
  {
    Vault wrong;
    assert(wrong.open(dir, "synthetic-device-b"));
    std::array<char,65> other{}; assert(wrong.installationId(other) && other!=deviceId);
    assert(!wrong.load("sync/account-a/v1", output, n));
  }
  {
    Vault same; assert(same.open(dir,"synthetic-device-a"));
    std::array<char,65> restored{}; assert(same.installationId(restored) && restored==deviceId);
  }
  const auto file = path + "/vault.bin";
  chmod(file.c_str(), 0644);
  {
    Vault v;
    assert(v.open(dir, "synthetic-device-a"));
    assert(!v.load("sync/account-a/v1", output, n));
  }
  chmod(file.c_str(), 0600);
  for (off_t offset : {0, 4, 18, 35}) {
    Vault v;
    assert(v.open(dir, "synthetic-device-a"));
    assert(v.save("sync/account-a/v1", secret));
    int fd = open(file.c_str(), O_RDWR);
    assert(fd >= 0);
    uint8_t byte = 0;
    assert(pread(fd, &byte, 1, offset) == 1);
    byte ^= 0x80;
    assert(pwrite(fd, &byte, 1, offset) == 1);
    close(fd);
    assert(!v.load("sync/account-a/v1", output, n) && n == 0 && output[0] == 0);
  }
  const auto seed = path + "/vault.seed";
  chmod(seed.c_str(), 0644);
  {
    Vault v;
    assert(!v.open(dir, "synthetic-device-a"));
  }
  chmod(seed.c_str(), 0600);
  const auto stage = path + "/vault.partial";
  int fd = open(stage.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  assert(fd >= 0);
  close(fd);
  {
    Vault v;
    assert(v.open(dir, "synthetic-device-a"));
    assert(v.save("sync/account-a/v1", secret));
  }
  assert(access(stage.c_str(), F_OK) != 0);
  assert(symlink("vault.seed", stage.c_str()) == 0);
  {
    Vault v;
    assert(!v.open(dir, "synthetic-device-a"));
  }
  unlink(stage.c_str());
  chmod(dir, 0755);
  {
    Vault v;
    assert(!v.open(dir, "synthetic-device-a"));
  }
  chmod(dir, 0700);
  unlink(file.c_str());
  unlink((path + "/vault.seed").c_str());
  rmdir(dir);
}
