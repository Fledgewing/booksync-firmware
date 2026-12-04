// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "Http.h"
#include "Value.h"
#include "booksync/interface/AccountForm.h"
#include "booksync/services/CatalogSource.h"
#include "booksync/services/Queries.h"
#include "booksync/services/ServerAdapter.h"
namespace booksync::posix {
// Optional POSIX basic-reader plugin contract, extending the existing neutral
// adapter. Aliases and selections remain opaque to Library and IPC.
struct ProgressPoint {
  bool present = false, percentageKnown = false, reset = false, web = false;
  double percentage = 0;
  uint64_t at = 0;
  std::string position, label;
};
enum class ProgressExchange { Confirmed, NotCommitted, Uncertain, Unavailable };
class ReaderAdapter : public ServerAdapter {
 public:
  using Phase = PhaseOutcome (*)(void*, const SyncWriterToken&, const PhaseRequest&);
  void progressPhase(Phase callback, void* context) {
    phase_ = callback;
    phaseContext_ = context;
  }
  PhaseOutcome syncPhase(const SyncWriterToken& t, const PhaseRequest& r) override {
    return phase_ ? phase_(phaseContext_, t, r) : PhaseOutcome::Unavailable;
  }
  virtual ProgressExchange progress(const SyncWriterToken&, std::string_view, ProgressPoint&, bool, bool) {
    return ProgressExchange::Unavailable;
  }
  virtual void deviceIdentity(std::string_view) {}
  virtual std::string_view authority() const = 0;
  virtual wire::Id bootstrapPlan(wire::Value& out) const {
    auto n = out.object();
    out.set(n, "plugins", out.array());
    out.set(n, "modules", out.array());
    return n;
  }
  virtual QueryFields catalogQueryFields() const { return 0; }
  virtual void clearLogin() {}
  virtual bool prepare(AccountEntry&, CredentialCapture&) = 0;
  virtual bool validate(const CredentialCapture&) = 0;
  virtual bool verifyTransfer(const CatalogRow&, uint8_t, int, const std::string&) { return false; }
  virtual bool transfer(const CatalogRow&, uint8_t choice, int directory, const std::string& leaf,
                        std::atomic<uint64_t>&) = 0;

 private:
  Phase phase_ = nullptr;
  void* phaseContext_ = nullptr;
};
std::unique_ptr<ReaderAdapter> defaultReaderAdapter(const HttpOptions&, const std::atomic<bool>&);
}  // namespace booksync::posix
