// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
namespace booksync::posix::wire {
using Id = uint16_t;
enum class Type : uint8_t { Null, Object, Array, Text, Number, Boolean };
struct Node {
  Type type = Type::Null;
  Id first = 0, last = 0, next = 0;
  std::string_view key, text;
  double number = 0;
};
// Host worker arena, reused across calls. Fixed 1024-node / 64-KiB ceilings;
// allocated once with the bridge, never a firmware stack or paint allocation.
class Value {
 public:
  static constexpr size_t Nodes = 1024, Bytes = 65536;
  ~Value() { clear(); }
  void clear();
  bool good() const { return good_; }
  Id make(Type);
  Id object() { return make(Type::Object); }
  Id array() { return make(Type::Array); }
  Id text(std::string_view);
  Id number(double);
  Id boolean(bool b) {
    auto n = make(Type::Boolean);
    nodes_[n].number = b;
    return n;
  }
  void set(Id, std::string_view key, Id);
  void add(Id parent, Id child) { set(parent, {}, child); }
  Id get(Id, std::string_view key) const;
  const Node& operator[](Id n) const { return nodes_[n < count_ ? n : 0]; }
  std::string_view str(Id n) const { return (*this)[n].type == Type::Text ? (*this)[n].text : std::string_view{}; }
  double num(Id n, double fallback = 0) const { return (*this)[n].type == Type::Number ? (*this)[n].number : fallback; }
  bool flag(Id n, bool fallback = false) const {
    return (*this)[n].type == Type::Boolean ? (*this)[n].number != 0 : fallback;
  }
  Id parse(std::string_view);
  bool encode(Id, std::string&, bool lua = true, size_t limit = 16384) const;
  Id copy(const Value&, Id);

 private:
  std::array<Node, Nodes> nodes_{};
  std::array<char, Bytes> bytes_{};
  size_t count_ = 1, used_ = 0;
  bool good_ = true;
  std::string_view save(std::string_view);
  std::string_view input_;
  size_t at_ = 0;
  void space();
  bool string(std::string_view&);
  Id value(unsigned depth);
  bool emit(Id, std::string&, bool, size_t, unsigned) const;
};
}  // namespace booksync::posix::wire
