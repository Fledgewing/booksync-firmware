#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
using nvs_handle_t = unsigned;
constexpr int ESP_OK = 0, ESP_ERR_NVS_NOT_FOUND = 1, NVS_READONLY = 0, NVS_READWRITE = 1;
inline std::string legacyBlob;
inline uint8_t migrationMarker = 0;
inline bool failCommit = false;
inline int nvs_open(const char*, int, nvs_handle_t* h) {
  *h = 1;
  return 0;
}
inline int nvs_get_u8(nvs_handle_t, const char*, uint8_t* v) {
  *v = migrationMarker;
  return migrationMarker ? 0 : 1;
}
inline int nvs_get_blob(nvs_handle_t, const char*, void* out, size_t* n) {
  if (legacyBlob.empty()) return 1;
  if (*n != legacyBlob.size()) return -1;
  memcpy(out, legacyBlob.data(), *n);
  return 0;
}
inline int nvs_set_u8(nvs_handle_t, const char*, uint8_t v) {
  if (!failCommit) migrationMarker = v;
  return 0;
}
inline int nvs_commit(nvs_handle_t) { return failCommit ? -1 : 0; }
inline void nvs_close(nvs_handle_t) {}
