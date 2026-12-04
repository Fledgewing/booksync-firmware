// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FilePublish.h"
namespace booksync::storage {
// Saved neutral service number from the approved picker. No credentials or
// adapter identity. Main-loop storage owner only, outside paint/network leases.
class NativeServiceChoice final {
 public:
  explicit NativeServiceChoice(PublishPaths paths) : paths_(paths) {}
  bool load(uint16_t&);
  bool save(uint16_t);
  bool seedIfMissing(uint16_t);

 private:
  PublishPaths paths_;
  static bool validate(FsFile&, void*);
};
}  // namespace booksync::storage
