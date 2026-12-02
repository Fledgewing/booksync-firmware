#pragma once
#include <string>
struct BookSyncFile {
  static std::string cachePathFor(const std::string& book) { return "/cache" + book; }
  static void onFinishedChanged(const std::string&, bool) {}
};
