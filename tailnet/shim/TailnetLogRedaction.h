// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
namespace tailnetlog {
inline bool contains(const char* text, const char* needle) {
  if (!text) return false;
  for (; *text; ++text) {
    size_t i = 0;
    while (text[i] && needle[i]) {
      const char c = text[i] >= 'A' && text[i] <= 'Z' ? text[i] + ('a' - 'A') : text[i];
      if (c != needle[i]) break;
      ++i;
    }
    if (!needle[i]) return true;
  }
  return false;
}
// Inspect the format BEFORE formatting or forwarding varargs. Auth URLs are
// bearer capabilities; neither serial nor the retained log ring may see them.
inline bool sensitive(const char* format) {
  return contains(format, "server_url") || contains(format, "username") || contains(format, "userkey") ||
         contains(format, "device_id") || contains(format, "reader_id") || contains(format, "login url") ||
         contains(format, "authurl") || contains(format, "auth_url") || contains(format, "password") ||
         contains(format, "token") || contains(format, "key") || contains(format, "secret");
}
// Fixed public event codes discard the format arguments entirely. In particular,
// a direct-path event can carry a private hostname: it must never be formatted.
inline unsigned publicEvent(const char* tag, const char* format) {
  if (contains(tag, "ml_derp")) {
    if (contains(format, "derp read error:")) return 1;
    if (contains(format, "derp write failed")) return 2;
    if (contains(format, "derp reconnect requested")) return 3;
    if (contains(format, "derp handshake complete, connected")) return 4;
    if (contains(format, "derp disconnected")) return 5;
    if (contains(format, "derp payload timeout")) return 7;
    if (contains(format, "tls read failed:")) return 8;
    if (contains(format, "tls write failed:")) return 9;
    if (contains(format, "derp reconnect attempt")) return 10;
  }
  if (contains(tag, "ml_wg_mgr") && contains(format, "expired, reverting to derp")) return 6;
  return 0;
}
// Third-party control/crypto logs include anonymous JSON fields and raw map
// snippets, so their format alone cannot establish that arguments are public.
// Keep the shim's bounded status/heap/error diagnostics; suppress library data.
inline bool libraryData(const char* tag) {
  return contains(tag, "ml_") || contains(tag, "microlink") || contains(tag, "wireguard") || contains(tag, "wg");
}
}  // namespace tailnetlog
