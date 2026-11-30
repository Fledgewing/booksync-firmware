// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FilePublish.h"
#include "booksync/services/Recovery.h"
namespace booksync::storage {
class RecoveryStore final {
 public:
  bool load(RecoveryLedger& out);
  bool save(const RecoveryLedger& value);
  bool exportReports(const RecoveryLedger& value);

 private:
  uint8_t bytes_[96]{};  // Reused codec workspace, never a task-stack or heap payload.
  static bool valid(FsFile&, void*);
  static bool validExport(FsFile&, void*);
};
static_assert(sizeof(RecoveryStore) <= 96);
}  // namespace booksync::storage
