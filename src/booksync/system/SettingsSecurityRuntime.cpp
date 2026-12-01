// SPDX-License-Identifier: GPL-3.0-or-later
// Record/hash compatibility with Fledgewing's GPL SettingsPin.cpp (2026).
#include "SettingsSecurityRuntime.h"

#include <DeviceSecret.h>
#include <Logging.h>
#include <mbedtls/sha256.h>

#include <atomic>
#include <cstring>

#include "booksync/services/LocalLibrary.h"
#include "booksync/services/SettingsSecurity.h"
#ifdef SIMULATOR
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#else
#include <nvs.h>
#endif
namespace booksync {
namespace {
struct PinRecord {
  uint8_t salt[16], hash[32];
};
enum class PinRead : uint8_t { Absent, Present, Error };
SettingsSecurity security;
std::atomic<bool> authorized{false};
std::atomic<PinRead> cachedPin{PinRead::Error};
#ifdef SIMULATOR
bool failSave = false;
const char* pinPath() {
  const auto* p = std::getenv("CROSSINK_SETTINGS_PIN_PATH");
  return p ? p : ".booksync-settings-pin";
}
#endif
void eraseBytes(void* buffer, unsigned n) {
  volatile uint8_t* p = static_cast<uint8_t*>(buffer);
  while (n--) *p++ = 0;
}
PinRead readPin(PinRecord& record) {
#ifdef SIMULATOR
  const int fd = ::open(pinPath(), O_RDONLY | O_NOFOLLOW);
  if (fd < 0) return errno == ENOENT ? PinRead::Absent : PinRead::Error;
  struct stat st{};
  const bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == sizeof(record) &&
                  ::read(fd, &record, sizeof(record)) == sizeof(record);
  ::close(fd);
  return ok ? PinRead::Present : PinRead::Error;
#else
  nvs_handle_t handle;
  const auto opened = nvs_open("crossink_pin", NVS_READONLY, &handle);
  if (opened != ESP_OK) return opened == ESP_ERR_NVS_NOT_FOUND ? PinRead::Absent : PinRead::Error;
  size_t n = sizeof(record);
  const auto result = nvs_get_blob(handle, "v1", &record, &n);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) return PinRead::Absent;
  return result == ESP_OK && n == sizeof(record) ? PinRead::Present : PinRead::Error;
#endif
}
bool hashPin(const PinRecord& record, const SettingsCode& code, uint8_t (&hash)[32]) {
  uint8_t input[20];
  std::memcpy(input, record.salt, 16);
  for (unsigned i = 0; i < 4; ++i) input[16 + i] = uint8_t('0' + code[i]);
  const bool ok = mbedtls_sha256(input, sizeof(input), hash, 0) == 0;
  eraseBytes(input, sizeof(input));
  return ok;
}
bool verifyPin(void*, const SettingsCode& code) {
  PinRecord record{};
  uint8_t hash[32]{};
  const bool read = readPin(record) == PinRead::Present;
  const bool hashed = read && hashPin(record, code, hash);
  uint8_t diff = 0;
  for (unsigned i = 0; i < 32; ++i) diff |= hash[i] ^ record.hash[i];
  eraseBytes(&record, sizeof(record));
  eraseBytes(hash, sizeof(hash));
  return hashed && !diff;
}
bool storePin(void*, const SettingsCode& code) {
#ifdef SIMULATOR
  if (failSave) {
    failSave = false;
    return false;
  }
#endif
  PinRecord record{};
  if (!secureRandomBytes(record.salt, sizeof(record.salt)) || !hashPin(record, code, record.hash)) {
    eraseBytes(&record, sizeof(record));
    return false;
  }
  bool ok = false;
#ifdef SIMULATOR
  // The simulator's NVS equivalent lives outside SD, uses restrictive permissions,
  // and publishes atomically. The temporary name is local to one process.
  char temp[192]{};
  if (std::snprintf(temp, sizeof(temp), "%s.tmp", pinPath()) < int(sizeof(temp))) {
    const int fd = ::open(temp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
    if (fd >= 0) {
      ok = ::write(fd, &record, sizeof(record)) == sizeof(record) && fsync(fd) == 0;
      if (::close(fd) != 0) ok = false;
      if (ok) ok = ::rename(temp, pinPath()) == 0;
      if (!ok) ::unlink(temp);
    }
  }
#else
  nvs_handle_t handle;
  if (nvs_open("crossink_pin", NVS_READWRITE, &handle) == ESP_OK) {
    ok = nvs_set_blob(handle, "v1", &record, sizeof(record)) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
  }
#endif
  eraseBytes(&record, sizeof(record));
  return ok;
}
bool removePin(void*) {
#ifdef SIMULATOR
  if (failSave) {
    failSave = false;
    return false;
  }
  return ::unlink(pinPath()) == 0;
#else
  nvs_handle_t handle;
  if (nvs_open("crossink_pin", NVS_READWRITE, &handle) != ESP_OK) return false;
  const bool ok = nvs_erase_key(handle, "v1") == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
#endif
}
}  // namespace
bool settingsSecurityLocked() { return !authorized && cachedPin != PinRead::Absent; }
void refreshSettingsSecurity() {
  PinRecord record{};
  cachedPin = readPin(record);
  eraseBytes(&record, sizeof(record));
  bindSettingsAuthorization([] { return !settingsSecurityLocked(); });
  if (cachedPin == PinRead::Error) LOG_ERR("BSC4", "Settings code record unavailable");
}
void relockSettingsSecurity() { authorized = false; }
bool enterSettingsSecurity(bool gate) {
  PinRecord record{};
  const auto state = readPin(record);
  eraseBytes(&record, sizeof(record));
  if (!security.enterSecurity(state != PinRead::Absent, state != PinRead::Error, gate, authorized)) return false;
  bindSettingsSecurityAccess(
      {&security, [](void* c) { return static_cast<SettingsSecurity*>(c)->securityView(); },
       [](void* c, SecurityRequest r) { return static_cast<SettingsSecurity*>(c)->submitSecurity(r); }});
  return true;
}
bool workSettingsSecurity() {
  const bool changed = security.workSecurity({nullptr, verifyPin, storePin, removePin});
  if (changed && security.securityView().authorized) {
    authorized = true;
    refreshSettingsSecurity();
  }
  return changed;
}
void leaveSettingsSecurity() {
  security.retireSecurity(security.securityView().epoch);
  bindSettingsSecurityAccess({});
}
#ifdef SIMULATOR
void failNextSettingsCodeSave() { failSave = true; }
#endif
}  // namespace booksync
