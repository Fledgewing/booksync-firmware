// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalUpdateIo.h"

#include <Logging.h>
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <Arduino.h>
#include <RecoveryBoot.h>
#include <esp_flash.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <sdkconfig.h>

#include <algorithm>
#include <cstring>
namespace {
const esp_partition_t* running() { return esp_ota_get_running_partition(); }
const esp_partition_t* inactive() { return esp_ota_get_next_update_partition(nullptr); }
const esp_partition_t* slot(uint8_t index) {
  if (index > 1) return nullptr;
  return esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, static_cast<esp_partition_subtype_t>(ESP_PARTITION_SUBTYPE_APP_OTA_0 + index), nullptr);
}
class DeviceUpdateIo final : public HalUpdateIo {
 public:
  bool slots(HalUpdateSlots& out) override {
    const auto* current = running();
    const auto* next = inactive();
    if (!current || !next || current == next || current->size != next->size ||
        current->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_0 || current->subtype > ESP_PARTITION_SUBTYPE_APP_OTA_1)
      return false;
    uint8_t chip[2];
    if (esp_partition_read(current, 12, chip, sizeof(chip)) != ESP_OK) return false;
    out.capacity = next->size;
    out.chip = uint16_t(chip[0]) | (uint16_t(chip[1]) << 8);
    out.running = uint8_t(current->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_0);
    return true;
  }
  bool readLayout(size_t offset, uint8_t* out, size_t length) override {
    if ((!out && length) || offset > 0xc00 || length > 0xc00 - offset) return false;
    alignas(16) uint8_t scratch[128];
    while (length) {
      const auto chunk = std::min(length, sizeof(scratch));
      if (esp_flash_read(nullptr, scratch, CONFIG_PARTITION_TABLE_OFFSET + offset, chunk) != ESP_OK) return false;
      memcpy(out, scratch, chunk);
      out += chunk;
      offset += chunk;
      length -= chunk;
    }
    return true;
  }
  bool readSlot(uint8_t index, size_t offset, uint8_t* out, size_t length) override {
    const auto* source = slot(index);
    if ((!out && length) || !source || offset > source->size || length > source->size - offset) return false;
    // SDK flash/cache operations receive only an internal task-stack buffer;
    // an S3 session's destination may reside in PSRAM.
    alignas(16) uint8_t scratch[128];
    while (length) {
      const auto chunk = std::min(length, sizeof(scratch));
      if (esp_partition_read(source, offset, scratch, chunk) != ESP_OK) return false;
      memcpy(out, scratch, chunk);
      out += chunk;
      offset += chunk;
      length -= chunk;
    }
    return true;
  }
  bool eraseInactive(size_t offset, size_t length) override {
    const auto* target = inactive();
    const auto* current = running();
    if (!target || !current || target->address == current->address || offset > target->size ||
        length > target->size - offset || offset % 4096 || length % 4096)
      return false;
    return esp_partition_erase_range(target, offset, length) == ESP_OK;
  }
  bool writeInactive(size_t offset, const uint8_t* bytes, size_t length) override {
    const auto* target = inactive();
    const auto* current = running();
    if ((!bytes && length) || !target || !current || target->address == current->address || offset > target->size ||
        length > target->size - offset)
      return false;
    alignas(16) uint8_t scratch[128];
    while (length) {
      const auto chunk = std::min(length, sizeof(scratch));
      memcpy(scratch, bytes, chunk);
      if (esp_partition_write(target, offset, scratch, chunk) != ESP_OK) return false;
      bytes += chunk;
      offset += chunk;
      length -= chunk;
    }
    return true;
  }
  bool selectInactive() override {
    const auto* target = inactive();
    const auto* current = running();
    return target && current && target->address != current->address && freeink::recovery::switchBootPartition(target);
  }
  void cooperate() override { delay(1); }
  void restartUpdate() override { ESP.restart(); }
};
}  // namespace
#else
namespace {
// A native build has no device flash. Scenarios inject their own persisted
// slot backend through the same interface; there is no implicit fake success.
class DeviceUpdateIo final : public HalUpdateIo {
 public:
  bool slots(HalUpdateSlots&) override { return false; }
  bool readLayout(size_t, uint8_t*, size_t) override { return false; }
  bool readSlot(uint8_t, size_t, uint8_t*, size_t) override { return false; }
  bool eraseInactive(size_t, size_t) override { return false; }
  bool writeInactive(size_t, const uint8_t*, size_t) override { return false; }
  bool selectInactive() override { return false; }
  void restartUpdate() override {}
};
}  // namespace
#endif

#ifndef SIMULATOR
HalUpdateIo& deviceUpdateIo() {
  static DeviceUpdateIo io;
  return io;
}

#endif
