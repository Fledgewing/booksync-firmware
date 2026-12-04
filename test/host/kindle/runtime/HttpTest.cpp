#include <fcntl.h>
#include <unistd.h>

#include <atomic>
#include <cassert>
#include <chrono>
#include <string>
#include <thread>

#include "Http.h"
int main(int argc, char** argv) {
  assert(argc == 7);
  booksync::posix::HttpOptions options;
  options.caFile = argv[1];
  options.proxyHost = argv[2];
  options.proxyPort = std::stoi(argv[3]);
  options.timeoutMs = 2000;
  std::atomic<bool> cancel{false};
  booksync::posix::Http http(options, cancel);
  const std::string mode = argv[6];
  int dir = open(argv[5], O_RDONLY | O_DIRECTORY);
  assert(dir >= 0);
  std::atomic<uint64_t> received{0};
  std::string etag;
  if ((mode == "resume" || mode == "bad-range")) {
    int fd = openat(dir, "result.partial", O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    assert(write(fd, "abc", 3) == 3);
    close(fd);
    etag = "\"fixture\"";
  }
  if (mode == "cancel") cancel = true;
  std::thread canceler;
  if (mode == "mid-cancel")
    canceler = std::thread([&] {
      for (unsigned i = 0; i < 2000 && !received.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
      cancel = true;
    });
  bool ok = booksync::posix::download(http, argv[4], "Authorization: fixture\r\n", dir, "result", etag, received);
  if (canceler.joinable()) canceler.join();
  bool expect = mode == "success" || mode == "resume" || mode == "chunked" || mode == "redirect";
  assert(ok == expect);
  int result = openat(dir, "result", O_RDONLY);
  if (expect) {
    assert(result >= 0);
    char bytes[6];
    assert(read(result, bytes, 6) == 6);
    assert(std::string(bytes, 6) == "abcdef");
    close(result);
  } else
    assert(result < 0);
  close(dir);
}
