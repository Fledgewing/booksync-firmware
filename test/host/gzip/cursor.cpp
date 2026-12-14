// SPDX-License-Identifier: GPL-3.0-or-later
#include <GzipStream.h>

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "HalHttpEncoding.h"
struct Source {
  std::vector<uint8_t> bytes;
  size_t at = 0, fragment = 2048;
  bool allowed = true, failed = false;
  static int read(void* raw, uint8_t* out, size_t capacity) {
    auto& s = *static_cast<Source*>(raw);
    if (s.failed) return -1;
    const auto n = std::min({capacity, s.fragment, s.bytes.size() - s.at});
    std::copy_n(s.bytes.data() + s.at, n, out);
    s.at += n;
    return int(n);
  }
  static bool permitted(void* raw) { return static_cast<Source*>(raw)->allowed; }
};
std::vector<uint8_t> file(const char* path) {
  std::ifstream input(path, std::ios::binary);
  assert(input.good());
  return {std::istreambuf_iterator<char>(input), {}};
}
bool decode(const std::vector<uint8_t>& input, const std::vector<uint8_t>& expected, size_t limit, size_t fragment,
            size_t chunk) {
  Source source{input};
  source.fragment = fragment;
  GzipStream stream;
  if (!stream.begin(Source::read, Source::permitted, &source, limit)) return false;
  std::vector<uint8_t> output, buffer(chunk);
  int count;
  while ((count = stream.read(buffer.data(), buffer.size())) > 0)
    output.insert(output.end(), buffer.begin(), buffer.begin() + count);
  return count == 0 && stream.complete() && output == expected && source.at == source.bytes.size();
}
int main(int argc, char** argv) {
  assert(halHttpEncoding(" GZiP\t") == HalHttpEncoding::Gzip);
  assert(halHttpEncoding("identity") == HalHttpEncoding::Identity);
  assert(halHttpEncoding("") == HalHttpEncoding::Identity);
  for (auto value : {"br", "gzip, identity", "gzip\r\nprivate", "gzip; private"})
    assert(halHttpEncoding(value) == HalHttpEncoding::Unsupported);
  static_assert(sizeof(GzipStream) < 48 * 1024);
  if (argc == 2) {
    printf("%zu\n", sizeof(GzipStream));
    return 0;
  }
  assert(argc == 4);
  const auto compressed = file(argv[1]), plain = file(argv[2]);
  const bool valid = argv[3][0] == '1';
  for (auto fragment : {size_t(1), size_t(7), size_t(2048)})
    for (auto chunk : {size_t(1), size_t(128), size_t(32769)})
      assert(decode(compressed, plain, std::max(size_t(1), plain.size()), fragment, chunk) == valid);
  if (!valid) return 0;
  if (!plain.empty()) assert(!decode(compressed, plain, plain.size() - 1, 2048, 128));
  Source source{compressed};
  GzipStream stream;
  assert(stream.begin(Source::read, Source::permitted, &source, std::max(size_t(1), plain.size())));
  assert(stream.read(reinterpret_cast<uint8_t*>(&stream), 1) == -1);
  source.allowed = false;
  uint8_t byte;
  assert(stream.read(&byte, 1) == -1);
  source.allowed = true;
  assert(stream.read(&byte, 1) == -1);  // Cancellation is terminal until begin.
  source.at = 0;
  assert(stream.begin(Source::read, Source::permitted, &source, std::max(size_t(1), plain.size())));
  source.failed = true;
  while (stream.read(&byte, 1) > 0) {
  }
  assert(!stream.complete());
  printf("validated cursor bytes=%zu\n", sizeof(GzipStream));
}
