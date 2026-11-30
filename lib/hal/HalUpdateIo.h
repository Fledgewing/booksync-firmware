// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
struct HalUpdateSlots {
  uint32_t capacity = 0;
  uint16_t chip = 0xffff;
  uint8_t running = 0;
};
// Raw slot I/O only; the BookSync F32 owner must hold exclusive update admission
// and verify signature/metadata/complete bytes before erase/write/select. No UI
// caller receives this interface. Restart is a separate freshly admitted call.
class HalUpdateIo {
 public:
  virtual ~HalUpdateIo() = default;
  virtual bool slots(HalUpdateSlots&) = 0;
  virtual bool readLayout(size_t offset, uint8_t*, size_t) = 0;
  virtual bool readSlot(uint8_t index, size_t offset, uint8_t*, size_t) = 0;
  virtual bool eraseInactive(size_t offset, size_t) = 0;
  virtual bool writeInactive(size_t offset, const uint8_t*, size_t) = 0;
  virtual bool selectInactive() = 0;
  // Let the scheduler service watchdog/idle work between bounded flash chunks.
  virtual void cooperate() {}
  virtual void restartUpdate() = 0;
};
HalUpdateIo& deviceUpdateIo();

#ifdef SIMULATOR
// The pinned native HAL omits hardware flash; source scenarios provide a fake
// backend explicitly. An ordinary simulator session never reports fake success.
inline HalUpdateIo& deviceUpdateIo() {
  class Unavailable final : public HalUpdateIo {
   public:
    bool slots(HalUpdateSlots&) override { return false; }
    bool readLayout(size_t, uint8_t*, size_t) override { return false; }
    bool readSlot(uint8_t, size_t, uint8_t*, size_t) override { return false; }
    bool eraseInactive(size_t, size_t) override { return false; }
    bool writeInactive(size_t, const uint8_t*, size_t) override { return false; }
    bool selectInactive() override { return false; }
    void restartUpdate() override {}
  };
  static Unavailable io;
  return io;
}
#endif
