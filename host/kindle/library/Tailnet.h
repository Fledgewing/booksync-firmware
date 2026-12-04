// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Value.h"
namespace booksync::posix {
// Private local-control client. AuthURL is returned only as an IPC display value.
class Tailnet {
 public:
  void configure(std::string_view privateDirectory) { directory_ = privateDirectory; }
  wire::Id command(std::string_view, wire::Value&);

 private:
  std::string directory_, body_;
  wire::Value reply_;
  uint64_t pairUntil_ = 0;
  bool request(std::string_view method, std::string_view path, std::string_view body = {});
};
}  // namespace booksync::posix
