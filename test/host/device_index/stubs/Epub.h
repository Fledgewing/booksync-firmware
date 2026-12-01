// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>
#include <string>

// Host seam for the native EPUB cache resolver only. This fixture deliberately
// does not implement EPUB parsing or the production cache hash. Keep paths
// distinct per book, record worker access, and use the same in-memory card.
class Epub {
 public:
  Epub() = delete;
  static std::string resolveCachePathForFilePath(const std::string& path, const std::string& cacheDir) {
    card.events.emplace_back("cover-cache:" + path);
    return cacheDir + "/host-cover" + path;
  }
};
