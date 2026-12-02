#pragma once

#include <string_view>

// BookSync overlay policy. Keep retired upstream implementations on disk for
// rebases; source filters and these guards remove their firmware entry points.
#define CROSSINK_APP_CAP_NATIVE_PLUGIN_HOST 0
#define CROSSINK_APP_CAP_NATIVE_OPDS 0
#define CROSSINK_APP_CAP_NATIVE_RETIRED_THEMES 1

namespace RetiredNative {
// WebDAV otherwise treats an unregistered GET/PUT as an SD path. Retired API
// names must reach the ordinary 404 handler even when that SD file exists.
// Captive-portal redirects use the same reservation predicate.
constexpr bool isWebPath(std::string_view path) {
#if !CROSSINK_APP_CAP_NATIVE_PLUGIN_HOST
  if (path == "/plugin-host.js" || path == "/api/plugins" || path == "/plugin" || path == "/plugins-run" ||
      path == "/api/plugin-jobs" || path == "/api/plugin-jobs/claim" || path == "/api/plugin-jobs/complete" ||
      path == "/api/plugin-jobs/status" || path == "/api/crypto" || path == "/api/fetch" || path == "/api/book-key" ||
      path == "/api/plugin-fs") return true;
#endif
#if !CROSSINK_APP_CAP_NATIVE_OPDS
  if (path == "/api/opds" || path == "/api/opds/delete") return true;
#endif
  return false;
}
}  // namespace RetiredNative
