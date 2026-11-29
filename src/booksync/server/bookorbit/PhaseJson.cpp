// SPDX-License-Identifier: GPL-3.0-or-later
#include "PhaseJson.h"

#include <cmath>
#include <cstdlib>
#include <limits>
namespace booksync::server {
namespace {
bool digit(int c) { return c >= '0' && c <= '9'; }
int hex(int c) {
  if (digit(c)) return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
bool boundary(int c) {
  return c < 0 || c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ',' || c == ']' || c == '}';
}
}  // namespace
int PhaseJson::peek() {
  if (!good_ || eof_) return -1;
  if (at_ == count_) {
    const int n = read_ ? read_(context_, input_.data(), input_.size()) : -1;
    if (n < 0 || size_t(n) > input_.size()) {
      fail();
      return -1;
    }
    if (!n) {
      eof_ = true;
      return -1;
    }
    at_ = 0;
    count_ = size_t(n);
  }
  return uint8_t(input_[at_]);
}
int PhaseJson::take() {
  const int c = peek();
  if (c >= 0) ++at_;
  return c;
}
void PhaseJson::space() {
  while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') take();
}
bool PhaseJson::expect(char c) {
  space();
  return take() == c || fail();
}
bool PhaseJson::next(bool& first, char end) {
  space();
  if (peek() == end) {
    take();
    return false;
  }
  if (!first && !expect(',')) return false;
  first = false;
  space();
  if (peek() == end || peek() < 0) return fail();
  return good_;
}
bool PhaseJson::literal(std::string_view text) {
  space();
  for (char c : text)
    if (take() != c) return fail();
  return boundary(peek()) && good_ ? true : fail();
}
bool PhaseJson::null() { return literal("null"); }
bool PhaseJson::isNull() {
  space();
  return peek() == 'n';
}
bool PhaseJson::boolean(bool& out) {
  space();
  if (peek() == 't') {
    if (!literal("true")) return false;
    out = true;
    return true;
  }
  if (!literal("false")) return false;
  out = false;
  return true;
}
bool PhaseJson::string(char* out, size_t capacity, size_t maximum, size_t& count) {
  if (!expect('"')) return false;
  count = 0;
  auto put = [&](int c) {
    if (!c || count == maximum || (out && count == capacity)) return fail();
    if (out) out[count] = char(c);
    ++count;
    return true;
  };
  auto unicode = [&]() {
    int n = 0;
    for (unsigned i = 0; i < 4; ++i) {
      int h = hex(take());
      if (h < 0) return -1;
      n = n * 16 + h;
    }
    return n;
  };
  while (good_) {
    int c = take();
    if (c == '"') return true;
    if (c < 32) return fail();
    if (c == '\\') {
      c = take();
      if (c == 'u') {
        int cp = unicode();
        if (cp < 0) return fail();
        if (cp >= 0xd800 && cp <= 0xdbff) {
          if (take() != '\\' || take() != 'u') return fail();
          const int lo = unicode();
          if (lo < 0xdc00 || lo > 0xdfff) return fail();
          cp = 0x10000 + ((cp - 0xd800) << 10) + lo - 0xdc00;
        } else if (cp >= 0xdc00 && cp <= 0xdfff)
          return fail();
        if (cp < 0x80) {
          if (!put(cp)) return false;
        } else if (cp < 0x800) {
          if (!put(0xc0 | (cp >> 6)) || !put(0x80 | (cp & 63))) return false;
        } else if (cp < 0x10000) {
          if (!put(0xe0 | (cp >> 12)) || !put(0x80 | ((cp >> 6) & 63)) || !put(0x80 | (cp & 63))) return false;
        } else if (!put(0xf0 | (cp >> 18)) || !put(0x80 | ((cp >> 12) & 63)) || !put(0x80 | ((cp >> 6) & 63)) ||
                   !put(0x80 | (cp & 63)))
          return false;
        continue;
      }
      switch (c) {
        case '"':
        case '\\':
        case '/':
          break;
        case 'b':
          c = '\b';
          break;
        case 'f':
          c = '\f';
          break;
        case 'n':
          c = '\n';
          break;
        case 'r':
          c = '\r';
          break;
        case 't':
          c = '\t';
          break;
        default:
          return fail();
      }
    } else if (c >= 0x80) {
      const int lead = c;
      const unsigned extra = c >= 0xc2 && c <= 0xdf ? 1 : c >= 0xe0 && c <= 0xef ? 2 : c >= 0xf0 && c <= 0xf4 ? 3 : 0;
      if (!extra || !put(c)) return fail();
      for (unsigned i = 0; i < extra; ++i) {
        c = take();
        if (c < 0x80 || c > 0xbf ||
            (!i && ((lead == 0xe0 && c < 0xa0) || (lead == 0xed && c > 0x9f) || (lead == 0xf0 && c < 0x90) ||
                    (lead == 0xf4 && c > 0x8f))))
          return fail();
        if (!put(c)) return false;
      }
      continue;
    }
    if (!put(c)) return false;
  }
  return false;
}
bool PhaseJson::key(std::string_view& out) {
  size_t n = 0;
  if (!string(key_.data(), key_.size() - 1, key_.size() - 1, n) || !expect(':')) return false;
  key_[n] = 0;
  out = {key_.data(), n};
  return true;
}
bool PhaseJson::text(std::string_view& out, size_t maximum) {
  out = {};
  size_t n = 0;
  if (!arena_ || used_ > capacity_ || !string(arena_ + used_, capacity_ - used_, maximum, n)) return fail();
  out = {arena_ + used_, n};
  used_ += n;
  return true;
}
bool PhaseJson::numeric(char* out, size_t capacity, size_t& n) {
  space();
  n = 0;
  auto add = [&]() {
    if (n + 1 >= capacity) return fail();
    out[n++] = char(take());
    return true;
  };
  if (peek() == '-' && !add()) return false;
  if (!digit(peek())) return fail();
  if (peek() == '0') {
    if (!add() || digit(peek())) return fail();
  } else
    while (digit(peek()))
      if (!add()) return false;
  if (peek() == '.') {
    if (!add() || !digit(peek())) return fail();
    while (digit(peek()))
      if (!add()) return false;
  }
  if (peek() == 'e' || peek() == 'E') {
    if (!add()) return false;
    if (peek() == '+' || peek() == '-')
      if (!add()) return false;
    if (!digit(peek())) return fail();
    while (digit(peek()))
      if (!add()) return false;
  }
  out[n] = 0;
  return boundary(peek()) && good_ ? true : fail();
}
bool PhaseJson::integer(uint64_t& out) {
  char bytes[64];
  size_t n = 0;
  if (!numeric(bytes, sizeof(bytes), n)) return false;
  out = 0;
  for (size_t i = 0; i < n; ++i) {
    if (!digit(bytes[i])) return fail();
    const auto d = unsigned(bytes[i] - '0');
    if (out > (UINT64_MAX - d) / 10) return fail();
    out = out * 10 + d;
  }
  return true;
}
bool PhaseJson::number(double& out) {
  char bytes[64];
  size_t n = 0;
  if (!numeric(bytes, sizeof(bytes), n)) return false;
  char* end = nullptr;
  out = std::strtod(bytes, &end);
  return end == bytes + n && std::isfinite(out) ? true : fail();
}
bool PhaseJson::skip(unsigned depth) {
  if (depth > 12) return fail();
  space();
  const int c = peek();
  if (c == '{') {
    take();
    bool first = true;
    while (next(first, '}')) {
      size_t n = 0;
      if (!string(nullptr, 0, 128, n) || !expect(':') || !skip(depth + 1)) return false;
    }
    return good_;
  }
  if (c == '[') {
    take();
    bool first = true;
    while (next(first, ']'))
      if (!skip(depth + 1)) return false;
    return good_;
  }
  if (c == '"') {
    size_t n = 0;
    return string(nullptr, 0, 4 * 1024 * 1024, n);
  }
  if (c == 'n') return null();
  if (c == 't' || c == 'f') {
    bool b;
    return boolean(b);
  }
  char bytes[64];
  size_t n = 0;
  return numeric(bytes, sizeof(bytes), n);
}
bool PhaseJson::done() {
  space();
  return peek() < 0 && eof_ && good_;
}
}  // namespace booksync::server
