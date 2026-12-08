#pragma once
#include <string>
struct BookSyncFile {
  inline static unsigned publishingCalls = 0;
  static std::string documentId(const std::string&, bool persistSyncState = true) {
    if (persistSyncState) ++publishingCalls;
    return "0123456789abcdef0123456789abcdef";
  }
};
