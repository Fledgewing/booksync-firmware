// SPDX-License-Identifier: GPL-3.0-or-later
// Record/hash compatibility with Fledgewing's GPL SettingsPin.cpp (2026).
#include "SettingsSecurityRuntime.h"

#include <DeviceSecret.h>
#include <HalStorage.h>
#include <Logging.h>
#include <mbedtls/sha256.h>

#include <atomic>
#include <cstddef>
#include <cstring>

#include "booksync/services/LocalLibrary.h"
#include "booksync/services/SettingsSecurity.h"
#include "booksync/storage/FilePublish.h"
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
// Only this file carries the code. Never restore a backup after user deletion.
constexpr char codePath[] = "/settings-code.bin";
struct CodeFile {
  uint8_t magic[4];
  PinRecord record;
  uint8_t checksum[32];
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
bool writeCode(const PinRecord& record) {
  CodeFile file{{'B', 'S', 'C', '1'}, record, {}};
  bool ok =
      mbedtls_sha256(reinterpret_cast<const uint8_t*>(&file), offsetof(CodeFile, checksum), file.checksum, 0) == 0;
  // In-place publication deliberately leaves an invalid (locked) record after
  // a torn write. No .bak/.tmp can resurrect a code after deleting this file.
  auto out = ok ? Storage.open(codePath, O_WRONLY | O_CREAT | O_TRUNC) : HalFile{};
  ok = out && out.write(&file, sizeof(file)) == sizeof(file) && out.sync();
  if (!out.close()) ok = false;
  if (ok) ok = storage::FilePublish::syncParent(codePath);
  eraseBytes(&file, sizeof(file));
  if (!ok) LOG_ERR("BSC4", "Settings code file write failed");
  return ok;
}
PinRead readCode(PinRecord& record) {
  if (!Storage.ready()) return PinRead::Error;
  if (!Storage.exists(codePath)) return PinRead::Absent;
  CodeFile file{};
  uint8_t checksum[32]{};
  auto in = Storage.open(codePath, O_RDONLY);
  bool ok = in && !in.isDirectory() && in.fileSize() == sizeof(file) && in.read(&file, sizeof(file)) == sizeof(file);
  if (!in.close()) ok = false;
  ok = ok && !std::memcmp(file.magic, "BSC1", 4) &&
       mbedtls_sha256(reinterpret_cast<const uint8_t*>(&file), offsetof(CodeFile, checksum), checksum, 0) == 0 &&
       !std::memcmp(checksum, file.checksum, sizeof(checksum));
  if (ok) record = file.record;
  eraseBytes(&file, sizeof(file));
  eraseBytes(checksum, sizeof(checksum));
  return ok ? PinRead::Present : PinRead::Error;
}
// Migration metadata is not a code: once committed, a missing SD file always
// means no code, even if an old NVS blob survives. Commit only after SD sync.
PinRead legacyPin(PinRecord& record, bool& migrated) {
  migrated = false;
#ifdef SIMULATOR
  const int fd = ::open(pinPath(), O_RDONLY | O_NOFOLLOW);
  if (fd < 0) return errno == ENOENT ? PinRead::Absent : PinRead::Error;
  struct stat st{};
  const bool statOk = fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
  uint8_t marker = 0;
  migrated = statOk && st.st_size == 1 && ::read(fd, &marker, 1) == 1 && marker == 1;
  const bool ok =
      migrated || (statOk && st.st_size == sizeof(record) && ::read(fd, &record, sizeof(record)) == sizeof(record));
  ::close(fd);
  return ok ? (migrated ? PinRead::Absent : PinRead::Present) : PinRead::Error;
#else
  nvs_handle_t handle;
  const auto opened = nvs_open("crossink_pin", NVS_READONLY, &handle);
  if (opened != ESP_OK) return opened == ESP_ERR_NVS_NOT_FOUND ? PinRead::Absent : PinRead::Error;
  uint8_t marker = 0;
  const auto flag = nvs_get_u8(handle, "sd_v1", &marker);
  if (flag == ESP_OK && marker == 1) migrated = true;
  size_t n = sizeof(record);
  const auto result = migrated ? ESP_ERR_NVS_NOT_FOUND : nvs_get_blob(handle, "v1", &record, &n);
  nvs_close(handle);
  if (flag != ESP_OK && flag != ESP_ERR_NVS_NOT_FOUND) return PinRead::Error;
  if (result == ESP_ERR_NVS_NOT_FOUND) return PinRead::Absent;
  return result == ESP_OK && n == sizeof(record) ? PinRead::Present : PinRead::Error;
#endif
}
bool markMigrated() {
#ifdef SIMULATOR
  const int fd = ::open(pinPath(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
  if (fd < 0) return false;
  const uint8_t marker = 1;
  bool ok = ::write(fd, &marker, 1) == 1 && fsync(fd) == 0;
  if (::close(fd) != 0) ok = false;
  return ok;
#else
  nvs_handle_t handle;
  if (nvs_open("crossink_pin", NVS_READWRITE, &handle) != ESP_OK) return false;
  const bool ok = nvs_set_u8(handle, "sd_v1", 1) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
#endif
}
PinRead readPin(PinRecord& record) {
  bool migrated = false;
  PinRecord legacy{};
  const auto old = legacyPin(legacy, migrated);
  auto state = readCode(record);
  if (!migrated) {
    bool ok = Storage.ready();
    if (ok && state != PinRead::Present && old != PinRead::Absent) {
      // An unreadable legacy code migrates as an invalid locked sentinel. The
      // same one-file recovery works, without silently dropping protection.
      if (old == PinRead::Error) eraseBytes(&legacy, sizeof(legacy));
      ok = writeCode(legacy);
      state = ok ? readCode(record) : PinRead::Error;
    }
    if (!ok || !markMigrated()) {
      LOG_ERR("BSC4", "Settings code migration incomplete; keeping settings locked");
      state = PinRead::Error;
    }
  }
  eraseBytes(&legacy, sizeof(legacy));
  return state;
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
  const bool ok = Storage.ready() && writeCode(record);
  eraseBytes(&record, sizeof(record));
  return ok;
}
bool removePin(void*) {
#ifdef SIMULATOR
  if (failSave) {
    failSave = false;
    return false;
  }
#endif
  const bool ok = Storage.ready() && Storage.remove(codePath) && storage::FilePublish::syncParent(codePath);
  if (!ok) LOG_ERR("BSC4", "Settings code file removal failed");
  return ok;
}
}  // namespace
bool settingsSecurityLocked() { return !authorized && cachedPin != PinRead::Absent; }
void refreshSettingsSecurity() {
  PinRecord record{};
  cachedPin = readPin(record);
  if (cachedPin == PinRead::Error) authorized = false;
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
