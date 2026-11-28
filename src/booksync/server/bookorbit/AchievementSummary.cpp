// SPDX-License-Identifier: GPL-3.0-or-later
// Optional dashboard semantics follow BookSync companion AchievementSummary.kt.
#include "AchievementSummary.h"

#include <ArduinoJson.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
namespace booksync::server {
namespace {
constexpr size_t PoolBytes = 12288;
struct ExactSummaryInput {
  AchievementSummaryInput input;
  char buffer[128]{};
  size_t at = 0, available = 0, bytes = 0;
  bool begun = false, ended = false, closed = false, failed = false, oversize = false;
  int read() {
    if (!begun) {
      begun = true;
      return '[';
    }
    if (ended) {
      if (!closed) {
        closed = true;
        return ']';
      }
      return -1;
    }
    if (at == available) {
      const int n = input.read ? input.read(input.context, buffer, sizeof(buffer)) : -1;
      if (n < 0 || n > static_cast<int>(sizeof(buffer))) {
        failed = true;
        ended = true;
        return -1;
      }
      if (!n) {
        ended = true;
        closed = true;
        return ']';
      }
      if (size_t(n) > 128 * 1024 - bytes) {
        oversize = failed = ended = true;
        return -1;
      }
      at = 0;
      available = size_t(n);
      bytes += available;
    }
    return uint8_t(buffer[at++]);
  }
  size_t readBytes(char* out, size_t size) {
    size_t n = 0;
    while (n < size) {
      int c = read();
      if (c < 0) break;
      out[n++] = char(c);
    }
    return n;
  }
};
struct SummaryWorkspace final : ArduinoJson::Allocator {
  alignas(std::max_align_t) char pool[PoolBytes]{};
  size_t used = 0;
  ExactSummaryInput input{};
  JsonDocument filter{this}, doc{this};
  void* allocate(size_t size) override {
    constexpr auto alignment = alignof(std::max_align_t);
    if (size > PoolBytes) return nullptr;
    size = (size + alignment - 1) & ~(alignment - 1);
    if (size > PoolBytes - used || alignment > PoolBytes - used - size) return nullptr;
    std::memcpy(pool + used, &size, sizeof(size));
    void* result = pool + used + alignment;
    used += size + alignment;
    return result;
  }
  void deallocate(void*) override {}
  void* reallocate(void* previous, size_t size) override {
    if (!previous) return allocate(size);
    size_t old = 0;
    std::memcpy(&old, static_cast<char*>(previous) - alignof(std::max_align_t), sizeof(old));
    if (size <= old) return previous;
    auto* next = allocate(size);
    if (next) std::memcpy(next, previous, old);
    return next;
  }
};
// An exact one-element wrapper also rejects trailing values/garbage. ArduinoJson
// normally stops after the first root; no response suffix may be ignored here.

static_assert(sizeof(SummaryWorkspace) <= 13 * 1024);
bool numeric(JsonVariantConst value, double& out) {
  if (value.is<bool>() || (!value.is<double>() && !value.is<int64_t>() && !value.is<uint64_t>())) return false;
  out = value.as<double>();
  return std::isfinite(out);
}
bool count(JsonVariantConst value, uint64_t& out) {
  double n = 0;
  if (!numeric(value, n) || n < 0 || n > 1e12 || std::floor(n) != n) return false;
  out = uint64_t(n);
  return true;
}
size_t nameBytes(std::string_view text) {
  size_t at = 0, characters = 0;
  while (at < text.size() && characters < 80) {
    const auto c = uint8_t(text[at]);
    size_t n = 1;
    uint32_t cp = c;
    if (c >= 0xc2 && c <= 0xdf) {
      n = 2;
      cp = c & 31;
    } else if (c >= 0xe0 && c <= 0xef) {
      n = 3;
      cp = c & 15;
    } else if (c >= 0xf0 && c <= 0xf4) {
      n = 4;
      cp = c & 7;
    } else if (c >= 0x80 || c < 0x20)
      return 0;
    if (n > text.size() - at) return 0;
    for (size_t i = 1; i < n; ++i) {
      auto x = uint8_t(text[at + i]);
      if ((x & 0xc0) != 0x80) return 0;
      cp = (cp << 6) | (x & 63);
    }
    if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff))
      return 0;
    at += n;
    ++characters;
  }
  return at;
}
void savedName(JsonVariantConst field, std::array<char, 321>& out) {
  const auto text = field.as<JsonString>();
  if (!text) return;
  std::string_view value(text.c_str(), text.size());
  while (!value.empty() && uint8_t(value.front()) <= 0x20) value.remove_prefix(1);
  while (!value.empty() && uint8_t(value.back()) <= 0x20) value.remove_suffix(1);
  auto bytes = nameBytes(value);
  if (bytes) {
    std::memcpy(out.data(), value.data(), bytes);
    out[bytes] = 0;
  }
}
// Keep parsing and normalized-field extraction in separate bounded frames.
__attribute__((noinline)) AchievementAvailability decodeSavedAwardFields(JsonObjectConst root,
                                                                         AchievementSummary& out) {
  auto end = [&](AchievementAvailability result) {
    out.availability = result;
    return result;
  };
  if (root.isNull()) return end(AchievementAvailability::Unavailable);
  if (root["achievements"].isUnbound()) return end(AchievementAvailability::Unsupported);
  const auto value = root["achievements"];
  if (value.isNull()) return end(AchievementAvailability::Off);
  if (!value.is<JsonObjectConst>()) return end(AchievementAvailability::Unavailable);
  if (!count(value["earned"], out.earned) || !count(value["total"], out.total) || out.earned > out.total) {
    out = {};
    return end(AchievementAvailability::Unavailable);
  }
  savedName(value["latest"]["name"], out.latest);
  savedName(value["next"]["name"], out.next);
  const auto stamp = value["latest"]["awardedAt"].as<JsonString>();
  if (stamp && stamp.size() < out.awardedAt.size() && std::memchr(stamp.c_str(), 0, stamp.size()) == nullptr) {
    std::memcpy(out.awardedAt.data(), stamp.c_str(), stamp.size());
  }
  double progress = 0, threshold = 0;
  if (numeric(value["next"]["threshold"], threshold) && threshold > 0 && threshold <= 1e12 &&
      numeric(value["next"]["currentProgress"], progress) && progress >= 0 && progress <= threshold) {
    out.progressKnown = true;
    out.progress = progress;
    out.threshold = threshold;
  }
  return end(out.total ? AchievementAvailability::Ready : AchievementAvailability::Empty);
}
}  // namespace
AchievementAvailability decodeAchievementSummary(AchievementSummaryInput source, AchievementSummary& out) {
  out = {};
  auto end = [&](AchievementAvailability result) {
    out.availability = result;
    return result;
  };
  // Optional <=13 KiB worker allocation; a C3 task stack cannot hold JSON pools.
  // A fixed allocator bounds all parser allocations and is destroyed before publish.
  auto work = makeUniqueNoThrow<SummaryWorkspace>();
  if (!work) {
    LOG_ERR("BSAW", "Cannot allocate saved award decoder");
    return end(AchievementAvailability::Unavailable);
  }
  work->filter[0]["achievements"] = true;
  work->input.input = source;
  auto& input = work->input;
  const auto error = deserializeJson(work->doc, input, DeserializationOption::Filter(work->filter),
                                     DeserializationOption::NestingLimit(12));
  if (input.oversize) return end(AchievementAvailability::Oversize);
  if (input.failed) return end(AchievementAvailability::Unavailable);
  if (error)
    return end(error == DeserializationError::NoMemory ? AchievementAvailability::Oversize
                                                       : AchievementAvailability::Unavailable);
  return decodeSavedAwardFields(work->doc[0].as<JsonObjectConst>(), out);
}
AchievementAvailability decodeAchievementSummary(std::string_view raw, AchievementSummary& out) {
  if (raw.size() > 128 * 1024) {
    out = {};
    out.availability = AchievementAvailability::Oversize;
    return out.availability;
  }
  auto remaining = raw;
  auto read = [](void* context, char* bytes, size_t capacity) -> int {
    auto& value = *static_cast<std::string_view*>(context);
    const auto n = std::min(capacity, value.size());
    if (n) std::memcpy(bytes, value.data(), n);
    value.remove_prefix(n);
    return static_cast<int>(n);
  };
  return decodeAchievementSummary({read, &remaining}, out);
}
}  // namespace booksync::server
