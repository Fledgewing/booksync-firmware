// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
namespace booksync::posix {
void wipe(void*, size_t);
// The caller must provision a private, non-USB-exported mount. UID/mode
// validation cannot prove USB invisibility or protect against device root.
class Vault final {
 public:
  static constexpr size_t Maximum = 4096;
  ~Vault();
  Vault() = default;
  Vault(const Vault&) = delete;
  Vault& operator=(const Vault&) = delete;
  bool open(const char* privateDirectory, std::string_view device);
  bool save(std::string_view aad, std::span<const uint8_t> secret);
  bool load(std::string_view aad, std::span<uint8_t> output, size_t& bytes);
  bool installationId(std::array<char, 65>&) const;

 private:
  int directory_ = -1;
  std::array<uint8_t, 32> key_{};
  // Reused workspace: host-only, avoids large per-call stack allocations.
  std::array<uint8_t, Maximum + 32> buffer_{};
};
}  // namespace booksync::posix
