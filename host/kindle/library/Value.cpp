// SPDX-License-Identifier: GPL-3.0-or-later
#include "Value.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Vault.h"
namespace booksync::posix::wire {
void Value::clear() {
  wipe(bytes_.data(), used_);
  for (size_t i = 0; i < count_; ++i) nodes_[i] = {};
  count_ = 1;
  used_ = at_ = 0;
  good_ = true;
  input_ = {};
}
Id Value::make(Type t) {
  if (!good_ || count_ == Nodes) {
    good_ = false;
    return 0;
  }
  Id n = count_++;
  nodes_[n] = {};
  nodes_[n].type = t;
  return n;
}
std::string_view Value::save(std::string_view s) {
  if (s.size() > Bytes - used_) {
    good_ = false;
    return {};
  }
  char* p = bytes_.data() + used_;
  if (!s.empty()) memcpy(p, s.data(), s.size());
  used_ += s.size();
  return {p, s.size()};
}
Id Value::text(std::string_view s) {
  auto n = make(Type::Text);
  nodes_[n].text = save(s);
  return n;
}
Id Value::number(double v) {
  if (!std::isfinite(v)) {
    good_ = false;
    return 0;
  }
  auto n = make(Type::Number);
  nodes_[n].number = v;
  return n;
}
void Value::set(Id p, std::string_view key, Id c) {
  if (!p || !c || p >= count_ || c >= count_ || p == c || nodes_[c].next ||
      (nodes_[p].type != Type::Array && nodes_[p].type != Type::Object)) {
    good_ = false;
    return;
  }
  if (nodes_[p].type == Type::Object && (key.empty() || get(p, key))) {
    good_ = false;
    return;
  }
  nodes_[c].key = save(key);
  if (nodes_[p].last)
    nodes_[nodes_[p].last].next = c;
  else
    nodes_[p].first = c;
  nodes_[p].last = c;
}
Id Value::get(Id p, std::string_view k) const {
  if (!p || p >= count_) return 0;
  for (Id n = nodes_[p].first; n; n = nodes_[n].next)
    if (nodes_[n].key == k) return n;
  return 0;
}
void Value::space() {
  while (at_ < input_.size() &&
         (input_[at_] == ' ' || input_[at_] == '\n' || input_[at_] == '\r' || input_[at_] == '\t'))
    ++at_;
}
bool Value::string(std::string_view& out) {
  space();
  if (at_ == input_.size() || input_[at_++] != '"') return good_ = false;
  size_t start = used_;
  auto put = [&](unsigned c) {
    if (!c || used_ == Bytes) return good_ = false;
    bytes_[used_++] = char(c);
    return true;
  };
  auto hex = [&]() {
    unsigned v = 0;
    for (unsigned i = 0; i < 4; ++i) {
      if (at_ == input_.size()) {
        good_ = false;
        return 0u;
      }
      char c = input_[at_++];
      unsigned d = c >= '0' && c <= '9'   ? c - '0'
                   : c >= 'a' && c <= 'f' ? c - 'a' + 10
                   : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                          : 16;
      if (d == 16) good_ = false;
      v = v * 16 + d;
    }
    return v;
  };
  while (good_ && at_ < input_.size()) {
    unsigned c = uint8_t(input_[at_++]);
    if (c == '"') {
      out = {bytes_.data() + start, used_ - start};
      return true;
    }
    if (c < 32) break;
    if (c == '\\') {
      if (at_ == input_.size()) break;
      c = input_[at_++];
      if (c == 'u') {
        unsigned cp = hex();
        if (cp >= 0xd800 && cp <= 0xdbff) {
          if (at_ + 2 > input_.size() || input_.substr(at_, 2) != "\\u") break;
          at_ += 2;
          unsigned lo = hex();
          if (lo < 0xdc00 || lo > 0xdfff) break;
          cp = 0x10000 + ((cp - 0xd800) << 10) + lo - 0xdc00;
        } else if (cp >= 0xdc00 && cp <= 0xdfff)
          break;
        if (!good_) break;
        if (cp < 128) {
          if (!put(cp)) break;
        } else if (cp < 2048) {
          put(0xc0 | (cp >> 6));
          put(0x80 | (cp & 63));
        } else if (cp < 65536) {
          put(0xe0 | (cp >> 12));
          put(0x80 | ((cp >> 6) & 63));
          put(0x80 | (cp & 63));
        } else {
          put(0xf0 | (cp >> 18));
          put(0x80 | ((cp >> 12) & 63));
          put(0x80 | ((cp >> 6) & 63));
          put(0x80 | (cp & 63));
        }
        continue;
      }
      switch (c) {
        case '"':
        case '\\':
        case '/':
          break;
        case 'b':
          c = 8;
          break;
        case 'f':
          c = 12;
          break;
        case 'n':
          c = 10;
          break;
        case 'r':
          c = 13;
          break;
        case 't':
          c = 9;
          break;
        default:
          good_ = false;
      }
    }
    if (!put(c)) break;
  }
  return good_ = false;
}
Id Value::value(unsigned depth) {
  space();
  if (depth > 16 || at_ == input_.size()) {
    good_ = false;
    return 0;
  }
  char c = input_[at_];
  if (c == '{' || c == '[') {
    ++at_;
    auto p = make(c == '{' ? Type::Object : Type::Array);
    const char end = c == '{' ? '}' : ']';
    space();
    if (at_ < input_.size() && input_[at_] == end) {
      ++at_;
      return p;
    }
    while (good_) {
      std::string_view k;
      if (c == '{') {
        if (!string(k)) return 0;
        space();
        if (at_ == input_.size() || input_[at_++] != ':') break;
      }
      auto child = value(depth + 1);
      if (!child) return 0;
      set(p, k, child);
      space();
      if (at_ == input_.size()) break;
      char next = input_[at_++];
      if (next == end) return p;
      if (next != ',') break;
    }
  } else if (c == '"') {
    std::string_view s;
    if (string(s)) {
      auto n = make(Type::Text);
      nodes_[n].text = s;
      return n;
    }
  } else if (input_.substr(at_, 4) == "null") {
    at_ += 4;
    return make(Type::Null);
  } else if (input_.substr(at_, 4) == "true") {
    at_ += 4;
    return boolean(true);
  } else if (input_.substr(at_, 5) == "false") {
    at_ += 5;
    return boolean(false);
  } else {
    size_t begin = at_;
    if (c == '-') ++at_;
    if (at_ == input_.size()) {
      good_ = false;
      return 0;
    }
    if (input_[at_] == '0')
      ++at_;
    else {
      if (input_[at_] < '1' || input_[at_] > '9') {
        good_ = false;
        return 0;
      }
      while (at_ < input_.size() && input_[at_] >= '0' && input_[at_] <= '9') ++at_;
    }
    if (at_ < input_.size() && input_[at_] == '.') {
      size_t n = ++at_;
      while (at_ < input_.size() && input_[at_] >= '0' && input_[at_] <= '9') ++at_;
      if (n == at_) good_ = false;
    }
    if (at_ < input_.size() && (input_[at_] == 'e' || input_[at_] == 'E')) {
      ++at_;
      if (at_ < input_.size() && (input_[at_] == '+' || input_[at_] == '-')) ++at_;
      size_t n = at_;
      while (at_ < input_.size() && input_[at_] >= '0' && input_[at_] <= '9') ++at_;
      if (n == at_) good_ = false;
    }
    if (at_ - begin < 96 && good_) {
      char b[96]{};
      memcpy(b, input_.data() + begin, at_ - begin);
      return number(strtod(b, nullptr));
    }
  }
  good_ = false;
  return 0;
}
Id Value::parse(std::string_view input) {
  clear();
  if (input.size() > 8192) {
    good_ = false;
    return 0;
  }
  input_ = input;
  auto n = value(0);
  space();
  if (at_ != input_.size()) good_ = false;
  input_ = {};
  return good_ ? n : 0;
}
namespace {
void quoted(std::string& out, std::string_view s, bool lua) {
  out += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += char(c);
    } else if (c < 32 || c == 127) {
      char b[8];
      snprintf(b, sizeof(b), lua ? "\\%03u" : "\\u%04x", unsigned(c));
      out += b;
    } else
      out += char(c);
  }
  out += '"';
}
}  // namespace
bool Value::emit(Id n, std::string& out, bool lua, size_t limit, unsigned depth) const {
  if (depth > 16 || n >= count_ || out.size() > limit) return false;
  const auto& v = nodes_[n];
  switch (v.type) {
    case Type::Null:
      out += lua ? "nil" : "null";
      break;
    case Type::Text:
      quoted(out, v.text, lua);
      break;
    case Type::Boolean:
      out += v.number ? "true" : "false";
      break;
    case Type::Number: {
      char b[64];
      snprintf(b, sizeof(b), "%.17g", v.number);
      out += b;
      break;
    }
    case Type::Array:
    case Type::Object: {
      bool object = v.type == Type::Object;
      out += lua || object ? '{' : '[';
      bool first = true;
      for (Id c = v.first; c; c = nodes_[c].next) {
        if (!first) out += ',';
        first = false;
        if (object) {
          if (lua) out += '[';
          quoted(out, nodes_[c].key, lua);
          out += lua ? "]=" : ":";
        }
        if (!emit(c, out, lua, limit, depth + 1)) return false;
      }
      out += lua || object ? '}' : ']';
      break;
    }
  }
  return out.size() <= limit;
}
bool Value::encode(Id n, std::string& out, bool lua, size_t limit) const {
  out.clear();
  out.reserve(limit);
  return good_ && emit(n, out, lua, limit, 0);
}
Id Value::copy(const Value& other, Id n) {
  const auto& v = other[n];
  auto c = make(v.type);
  nodes_[c].text = save(v.text);
  nodes_[c].number = v.number;
  for (Id x = v.first; x; x = other[x].next) set(c, other[x].key, copy(other, x));
  return c;
}
}  // namespace booksync::posix::wire
