// Synthetic bounded slot backend and signed-image builder for host/native tests.
#pragma once
#include <openssl/sha.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#include "Record.h"
#include "Signer.h"
#include "booksync/system/UpdateNative.h"
namespace update_test {
using namespace booksync;
using namespace booksync::update;
struct Flash final : HalUpdateIo {
  static constexpr size_t capacity = 128 * 1024;
  std::array<uint8_t, 3072> table{};
  std::vector<uint8_t> images[2] = {std::vector<uint8_t>(capacity, 0xff), std::vector<uint8_t>(capacity, 0xff)};
  Board board = Board::Pro;
  uint16_t chip = 9;
  explicit Flash(Board b = Board::Pro) : board(b), chip(b == Board::C3 ? 5 : 9) {}
  uint8_t current = 0, next = 0;
  unsigned erases = 0, writes = 0, selects = 0, restarts = 0;
  bool eraseOk = true, writeOk = true, corruptReadback = false, selectOk = true;
  void (*mutateStage)() = nullptr;
  bool slots(HalUpdateSlots& out) override {
    out = {capacity, chip, current};
    return true;
  }
  bool readLayout(size_t off, uint8_t* data, size_t n) override {
    if (off > table.size() || n > table.size() - off) return false;
    memcpy(data, table.data() + off, n);
    return true;
  }
  bool readSlot(uint8_t index, size_t off, uint8_t* data, size_t n) override {
    if (index > 1 || off > capacity || n > capacity - off) return false;
    memcpy(data, images[index].data() + off, n);
    if (mutateStage && index == current) {
      auto callback = mutateStage;
      mutateStage = nullptr;
      callback();
    }
    if (corruptReadback && writes && index != current && off <= 500 && 500 < off + n) data[500 - off] ^= 1;
    return true;
  }
  bool eraseInactive(size_t off, size_t n) override {
    ++erases;
    if (!eraseOk || off > capacity || n > capacity - off) return false;
    memset(images[1 - current].data() + off, 0xff, n);
    return true;
  }
  bool writeInactive(size_t off, const uint8_t* data, size_t n) override {
    ++writes;
    if (!writeOk || off > capacity || n > capacity - off) return false;
    memcpy(images[1 - current].data() + off, data, n);
    return true;
  }
  bool selectInactive() override {
    ++selects;
    next = uint8_t(1 - current);
    return selectOk;
  }
  void restartUpdate() override { ++restarts; }
  void bootSelected() { current = next; }
};
inline void put32(uint8_t* bytes, uint32_t value) {
  for (unsigned n = 0; n < 4; ++n) bytes[n] = uint8_t(value >> (8 * n));
}
inline std::vector<uint8_t> image(const Flash& io, const char* product, const uint8_t* previous = nullptr) {
  std::vector<uint8_t> out(65584, 0);
  out[0] = 0xe9;
  out[1] = 1;
  out[12] = uint8_t(io.chip);
  out[23] = 1;
  put32(out.data() + 28, 65504);
  memcpy(out.data() + 96, descriptorFixture, sizeof(descriptorFixture));
  auto* descriptor = out.data() + 96;
  descriptor[17] = io.board == Board::Pro ? 1 : io.board == Board::Classic ? 2 : 3;
  SHA256(io.table.data(), io.table.size(), descriptor + 20);
  memset(descriptor + 116, 0, 48);
  memcpy(descriptor + 116, product, strlen(product));
  if (previous) memcpy(descriptor + 84, previous, 32);
  put32(descriptor + 164, descriptorCrc(descriptor, 164));
  uint8_t sum = 0xef;
  for (size_t n = 32; n < 65536; ++n) sum ^= out[n];
  out[65551] = sum;
  SHA256(out.data(), 65552, out.data() + 65552);
  return out;
}
inline Descriptor metadata(const std::vector<uint8_t>& bytes) {
  Descriptor d;
  (void)decodeDescriptor(bytes.data() + 96, 168, d);
  return d;
}
inline Feed::Release release(Signer& signer, const std::vector<uint8_t>& bytes, const char* product,
                             const char* stem = "firmware-x4-pro") {
  Feed::Release r{};
  snprintf(r.booksyncVersion, sizeof(r.booksyncVersion), "%s", product);
  snprintf(r.tagName, sizeof(r.tagName), "xteink-v%s+crossink.2.0.0", product);
  snprintf(r.firmwareUrl, sizeof(r.firmwareUrl), "%s-v%s-crossink.2.0.0.bin", stem, product);
  uint8_t digest[32];
  SHA256(bytes.data(), bytes.size(), digest);
  auto sha = hexBytes(digest, 32);
  memcpy(r.firmwareSha256, sha.c_str(), 65);
  r.firmwareSize = bytes.size();
  r.tagFound = r.booksyncVersionFound = r.firmwareFound = true;
  r.prerelease = true;
  signer.artifact(r);
  return r;
}
}  // namespace update_test
