// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace booksync::server {
// Negative routing evidence only. A positive always needs the original full
// journal/scope/source/revision checks; collisions cannot authorize a binding.
class BindingRegistryHint {
 public:
  void reset() {
    bits_.fill(0);
    complete_ = false;
    any_ = uncertain_ = false;
  }
  void complete() { complete_ = true; }
  bool ready() const { return complete_; }
  void disableAbsenceHints() { uncertain_ = true; }
  bool knownEmpty() const { return complete_ && !any_ && !uncertain_; }
  void add(std::string_view name) { probe(name, true); }
  bool possible(std::string_view name) { return !complete_ || uncertain_ || probe(name, false); }

 private:
  std::array<uint8_t, 256> bits_{};
  bool complete_ = false, any_ = false, uncertain_ = false;
  static char lowerRegistryChar(char c) { return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c; }
  static bool sameRegistryText(std::string_view text, std::string_view expected) {
    if (text.size() != expected.size()) return false;
    for (size_t i = 0; i < text.size(); ++i)
      if (lowerRegistryChar(text[i]) != expected[i]) return false;
    return true;
  }
  bool probe(std::string_view name, bool insert) {
    constexpr std::string_view prefix = "match-", suffix = ".journal";
    const bool resemblesRegistry =
        name.size() >= prefix.size() && sameRegistryText(name.substr(0, prefix.size()), prefix);
    const auto unknown = [&]() {
      if (insert && resemblesRegistry) uncertain_ = true;
      return true;
    };
    if (name.size() != 78 && name.size() != 82) return unknown();
    if (!sameRegistryText(name.substr(0, prefix.size()), prefix) ||
        !sameRegistryText(name.substr(70, suffix.size()), suffix) ||
        (name.size() == 82 && !sameRegistryText(name.substr(78), ".tmp") && !sameRegistryText(name.substr(78), ".bak")))
      return unknown();
    for (unsigned i = 6; i < 70; ++i)
      if (!((name[i] >= '0' && name[i] <= '9') ||
            (lowerRegistryChar(name[i]) >= 'a' && lowerRegistryChar(name[i]) <= 'f')))
        return unknown();
    if (insert) any_ = true;
    bool found = true;
    for (unsigned n = 0; n < 4; ++n) {
      unsigned hash = 0;
      for (unsigned j = 0; j < 4; ++j) {
        const char c = lowerRegistryChar(name[6 + 16 * n + j]);
        hash = hash * 16 + unsigned(c <= '9' ? c - '0' : c - 'a' + 10);
      }
      const unsigned bit = hash % (256 * 8);
      if (insert)
        bits_[bit / 8] |= uint8_t(1u << (bit % 8));
      else
        found &= bool(bits_[bit / 8] & uint8_t(1u << (bit % 8)));
    }
    return found;
  }
};
}  // namespace booksync::server
