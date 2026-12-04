// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "Http.h"
#include "booksync/interface/AccountForm.h"
#include "booksync/services/CatalogSource.h"
#include "booksync/services/ServerAdapter.h"
namespace booksync::posix {
// Optional POSIX basic-reader plugin contract, extending the existing neutral
// adapter. Aliases and selections remain opaque to Library and IPC.
class ReaderAdapter : public ServerAdapter {
 public:
  virtual bool prepare(AccountEntry&, CredentialCapture&) = 0;
  virtual bool validate(const CredentialCapture&) = 0;
  virtual bool transfer(const CatalogRow&, uint8_t choice, int directory, const std::string& leaf,
                        std::atomic<uint64_t>&) = 0;
};
std::unique_ptr<ReaderAdapter> defaultReaderAdapter(const HttpOptions&, const std::atomic<bool>&);
}  // namespace booksync::posix
