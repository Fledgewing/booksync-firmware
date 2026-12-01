// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Recovery.h"
namespace booksync {
// Allowlisted scalar evidence only. Never accepts logs, paths, URLs or secrets.
struct RecoverySoftware {
  uint32_t source = 0;  // First eight hexadecimal digits of the compiled source SHA.
  uint8_t major = 0, minor = 0, patch = 0;
  uint8_t profile = 0;  // 0 unknown, 1 C3, 2 S3. Fits the existing metadata padding.
};
struct RestartReport {
  uint32_t id = 0;
  uint32_t boot = 0;
  uint8_t reason = 0;
  uint8_t major = 0, minor = 0, patch = 0;
  uint32_t source = 0;
};
static_assert(sizeof(RestartReport) == 16);
struct RecoveryLedger {
  RestartReport reports[5]{};
  uint32_t nextId = 1;
  bool welcomed = false;
  bool newsSeen = false;
};
struct RecoveryPorts {
  void* context = nullptr;
  bool (*load)(void*, RecoveryLedger&) = nullptr;
  bool (*save)(void*, const RecoveryLedger&) = nullptr;
  bool (*exportReports)(void*, const RecoveryLedger&) = nullptr;
  // Validates foreground ownership, including any settings lock; no reset/bypass.
  bool (*basicAllowed)(void*) = nullptr;
};
class Recovery final {
 public:
  explicit Recovery(RecoveryPorts ports) : ports_(ports) {}
  bool boot(bool panic, uint32_t bootId, uint8_t reason, bool limited, bool upgrading, RecoverySoftware software = {});
  RecoveryView open(RecoveryScene scene);
  bool submit(RecoveryRequest request);
  void retire(uint32_t owner);
  // Serialized non-reading main-loop work; never called by paint.
  void work();
  RecoveryView recoveryView() const { return view_; }
  bool basic() const { return view_.basic; }
  bool firstRunPending() const { return ready_ && !upgrading_ && !welcomeRetired_ && !ledger_.welcomed; }
  bool newsPending() const { return ready_ && upgrading_ && !newsRetired_ && !ledger_.newsSeen; }
  const RecoveryLedger& ledger() const { return ledger_; }

 private:
  RecoveryPorts ports_;
  RecoveryLedger ledger_{};
  RecoveryView view_{};
  RecoveryRequest pending_{};
  uint32_t nextOwner_ = 0;
  RecoveryScene entry_ = RecoveryScene::Empty;
  bool ready_ = false, queued_ = false, exporting_ = false, upgrading_ = false;
  bool welcomeRetired_ = false, newsRetired_ = false, exportArmed_ = false;
  void scene(RecoveryScene next);
  void leaveOptions();
  bool checkpoint(const RecoveryLedger& next);
};
static_assert(sizeof(Recovery) <= 192);
}  // namespace booksync
