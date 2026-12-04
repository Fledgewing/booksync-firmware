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
// Third-party control/crypto logs include anonymous JSON fields and raw map
// snippets, so their format alone cannot establish that arguments are public.
// Keep the shim's bounded status/heap/error diagnostics; suppress library data.
inline bool libraryData(const char* tag) {
  return contains(tag, "ml_") || contains(tag, "microlink") || contains(tag, "wireguard") || contains(tag, "wg");
}
}  // namespace tailnetlog
