// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>

#include "FilePublish.h"
namespace booksync::storage {
// Physical recovery authority. No logical catalog/journal decoder is involved.
// Main/F11 serialized, like the projection writer; never called from painting.
class RefreshControl {
 public:
  enum Flag : uint32_t {
    Requested = 1,
    Spent = 2,
    Pending = 4,
    Worker = 8,
    Decode = 16,
    Quarantine = 32,
    Active = 64,
    Full = 128
  };
  static constexpr uint32_t Mask = 255;
  static constexpr PublishPaths Paths{"/.booksync/refresh.control", "/.booksync/refresh.control.tmp",
                                      "/.booksync/refresh.control.bak"};
  static constexpr const char* Block = "/.booksync/refresh.block";
  inline static bool resumedBoot = false;
  inline static bool bootBlocked = false;
  inline static std::atomic<bool> guardBoot{false};
  inline static uint32_t highWater = 0;
  inline static uint64_t decodeNamespace = 0;
  static uint32_t sum(const uint8_t* p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
  }
  static void put(uint8_t* p, uint64_t n, size_t bytes) {
    for (size_t i = 0; i < bytes; ++i) p[i] = uint8_t(n >> (8 * i));
  }
  static uint64_t get(const uint8_t* p, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
    return v;
  }
  static bool valid(FsFile& file, void*) {
    uint8_t b[32]{};
    return file.fileSize() == sizeof(b) && file.read(b, sizeof(b)) == sizeof(b) && !memcmp(b, "BRC2", 4) &&
           !(get(b + 4, 4) & ~Mask) && get(b + 8, 4) <= 100 && get(b + 12, 4) == 0 && get(b + 24, 4) == 0 &&
           get(b + 28, 4) == sum(b, 28);
  }
  static bool load(uint32_t& flags) {
    flags = Quarantine | Active;
    if (bootBlocked) return false;
    if (Storage.exists(Block)) return false;
    const auto selected = FilePublish::select(Paths, valid);
    if (selected == PublishedFile::Missing) {
      flags = 0;
      highWater = 0;
      decodeNamespace = 0;
      return true;
    }
    if (selected == PublishedFile::Unreadable) {
      LOG_ERR("BSC", "Refresh recovery record unreadable; bypass retained");
      return false;
    }
    auto file = Storage.open(selected == PublishedFile::Current ? Paths.current : Paths.backup, O_RDONLY);
    uint8_t b[32]{};
    const bool read = file && file.read(b, sizeof(b)) == sizeof(b);
    const bool closed = file.close();
    if (!read || !closed) return false;
    flags = uint32_t(get(b + 4, 4));
    highWater = uint32_t(get(b + 8, 4));
    decodeNamespace = get(b + 16, 8);
    return true;
  }
  static uint32_t flags() {
    uint32_t f;
    load(f);
    return f;
  }
  static bool save(uint32_t flags) {
    if ((flags & ~Mask) || (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync"))) return false;
    uint8_t b[32]{};
    memcpy(b, "BRC2", 4);
    put(b + 4, flags, 4);
    put(b + 8, highWater, 4);
    put(b + 16, decodeNamespace, 8);
    put(b + 28, sum(b, 28), 4);
    FilePublish out(Paths, valid);
    if (!out.begin(sizeof(b)) || !out.write(b, sizeof(b)) || !out.finish()) {
      LOG_ERR("BSC", "Refresh recovery publication failed");
      return false;
    }
    return true;
  }
  static bool change(uint32_t set, uint32_t clear = 0) {
    uint32_t f;
    if (!load(f)) return false;
    if (clear & Active) decodeNamespace = 0;
    return save((f | set) & ~clear);
  }
  static bool enterDecode(uint64_t ns) {
    uint32_t f;
    if (!load(f)) return false;
    decodeNamespace = ns;
    return save(f | Decode);
  }
  static bool mayRepair(uint64_t first, uint64_t second) {
    uint32_t f;
    if (!load(f)) return false;
    return !(f & Active) || !decodeNamespace || decodeNamespace == first || decodeNamespace == second;
  }
  static bool quarantine(bool active) { return change(Quarantine | (active ? uint32_t(Active) : 0u)); }
  static bool boot(bool panic) {
    resumedBoot = false;
    guardBoot = true;
    bootBlocked = false;
    uint32_t f;
    if (!load(f)) {
      bootBlocked = true;
      return false;
    }
    resumedBoot = f & (Pending | Requested);  // Continue an interrupted explicit refresh as well as a warm restart.
    if (panic && (f & (Worker | Decode))) f |= Quarantine | ((f & Decode) ? uint32_t(Active) : 0u);
    if (f & Pending) f |= Spent | Requested;
    f &= ~(Pending | Worker | Decode);
    guardBoot = true;
    const bool saved = save(f);
    bootBlocked = !saved;
    return saved;  // Applied before any catalog is decoded.
  }
  static bool request(bool startOver = false) {
    uint32_t f;
    if (!load(f)) return startOver && repair();
    if (!(f & Requested) || (startOver && (f & (Quarantine | Active)))) f &= ~Spent;
    if (!(f & Requested)) highWater = 0;
    return save(f | Requested | (startOver ? uint32_t(Full) : 0));
  }
  static bool beginProgress() {
    uint32_t f;
    if (!load(f)) return false;
    if (f & Requested) return true;  // A retry retains its saved high-water mark.
    highWater = 0;
    return save(f);  // A new background refresh starts at zero too.
  }
  static bool finishProgress() {
    uint32_t f;
    if (!load(f)) return false;
    highWater = 100;
    return save(f & ~(Requested | Pending | Worker | Decode | Full));
  }
  static bool progress(uint32_t value) {
    uint32_t f;
    if (!load(f)) return false;
    if (value <= highWater) return true;
    highWater = std::min<uint32_t>(value, 100);
    return save(f);
  }
  static bool prepareRestart() {
    uint32_t f;
    if (!load(f) || !(f & Requested) || (f & Spent)) return false;
    return save(f | Spent | Pending | Requested);
  }
  static bool cancel() { return change(0, Requested | Pending | Full); }
  static bool repair() {
    // Persist bypass BEFORE retiring any damaged recovery pointer.
    if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync")) return false;
    auto marker = Storage.open(Block, O_WRONLY | O_CREAT | O_TRUNC);
    const uint8_t one = 1;
    const bool written = marker && marker.write(&one, 1) == 1 && marker.sync();
    const bool closed = marker.close();
    if (!written || !closed || !FilePublish::syncParent(Block)) return false;
    for (const char* p : {Paths.current, Paths.staging, Paths.backup})
      if (Storage.exists(p) && !Storage.remove(p)) return false;
    decodeNamespace = 0;
    if (!save(Requested | Quarantine | Active | Full)) return false;
    if (!Storage.remove(Block) || !FilePublish::syncParent(Block)) return false;
    bootBlocked = false;
    return true;
  }
};
}  // namespace booksync::storage
