// SPDX-License-Identifier: GPL-3.0-or-later
#include "Recovery.h"

#include <Logging.h>
namespace booksync {
void Recovery::scene(RecoveryScene next) {
  view_.scene = next;
  ++view_.revision;
}
bool Recovery::checkpoint(const RecoveryLedger& next) {
  if (!ports_.save || !ports_.save(ports_.context, next)) {
    LOG_ERR("BSR", "Recovery checkpoint failed; original reports retained");
    view_.writable = false;
    return false;
  }
  ledger_ = next;
  view_.reports = 0;
  for (const auto& report : ledger_.reports)
    if (report.id) ++view_.reports;
  view_.writable = true;
  return true;
}
bool Recovery::boot(bool panic, uint32_t bootId, uint8_t reason, bool limited, bool upgrading,
                    RecoverySoftware software) {
  if (ready_) return true;  // Boot admission/capture is idempotent, including a deleted report.
  view_.limited = limited;
  upgrading_ = upgrading;
  if (!ports_.load || !ports_.load(ports_.context, ledger_)) {
    LOG_ERR("BSR", "Recovery ledger unreadable; preserving it");
    return false;
  }
  if (upgrading_) ledger_.welcomed = true;
  ready_ = true;
  view_.writable = true;
  for (const auto& report : ledger_.reports)
    if (report.id) ++view_.reports;
  if (!panic) return true;
  for (const auto& report : ledger_.reports)
    if (report.id && report.boot == bootId) return true;
  if (!bootId || !ledger_.nextId || ledger_.nextId == UINT32_MAX || reason > 31 || software.profile > 2) return false;
  auto next = ledger_;
  for (unsigned i = 4; i; --i) next.reports[i] = next.reports[i - 1];
  next.reports[0] = {next.nextId++,  bootId,         static_cast<uint8_t>(reason | (software.profile << 5)),
                     software.major, software.minor, software.patch,
                     software.source};
  return checkpoint(next);
}
RecoveryView Recovery::open(RecoveryScene requested) {
  if (!ready_ || nextOwner_ == UINT32_MAX) return {};
  switch (requested) {
    case RecoveryScene::Summary:
    case RecoveryScene::Options:
    case RecoveryScene::BasicConfirm:
    case RecoveryScene::ClearConfirm:
    case RecoveryScene::FirstRun:
    case RecoveryScene::News:
      break;
    default:
      return {};
  }
  retire(view_.owner);
  view_.owner = ++nextOwner_;
  view_.live = true;
  if (requested == RecoveryScene::Summary && !view_.reports) requested = RecoveryScene::Empty;
  entry_ = requested;
  scene(requested);
  return view_;
}
bool Recovery::submit(RecoveryRequest request) {
  if (!view_.live || queued_ || request.owner != view_.owner || request.revision != view_.revision) return false;
  if (request.action > RecoveryAction::Back) return false;
  pending_ = request;
  queued_ = true;
  return true;
}
void Recovery::retire(uint32_t owner) {
  if (owner != view_.owner) return;
  view_.live = false;
  queued_ = false;
  exporting_ = false;
  exportArmed_ = false;
}
void Recovery::leaveOptions() {
  if (entry_ == RecoveryScene::Summary)
    scene(RecoveryScene::Summary);
  else if (entry_ == RecoveryScene::BasicConfirm && view_.basic)
    scene(RecoveryScene::BasicActive);
  else
    retire(view_.owner);
}
void Recovery::work() {
  if (exporting_) {
    // Give the rendered progress screen an input frame before starting I/O.
    // A queued Back owns that frame and must not be lost to completion.
    if (queued_ && view_.live && pending_.owner == view_.owner && pending_.revision == view_.revision) {
      queued_ = exporting_ = exportArmed_ = false;
      scene(RecoveryScene::Options);
      return;
    }
    if (!exportArmed_) {
      exportArmed_ = true;
      return;
    }
    exporting_ = false;
    const bool saved = ports_.exportReports && ports_.exportReports(ports_.context, ledger_);
    if (!saved) LOG_ERR("BSR", "Local recovery export failed; original reports retained");
    if (view_.live) scene(saved ? RecoveryScene::ExportDone : RecoveryScene::ExportFailed);
    return;
  }
  if (!queued_) return;
  queued_ = false;
  if (!view_.live || pending_.owner != view_.owner || pending_.revision != view_.revision) return;
  const auto action = pending_.action;
  const bool second = action == RecoveryAction::Secondary;
  const bool back = action == RecoveryAction::Back;
  if (back && (view_.scene == RecoveryScene::FirstRun || view_.scene == RecoveryScene::News)) {
    auto next = ledger_;
    if (view_.scene == RecoveryScene::FirstRun) {
      next.welcomed = true;
      if (!upgrading_) next.newsSeen = true;
      welcomeRetired_ = true;
    } else {
      next.newsSeen = true;
      newsRetired_ = true;
    }
    checkpoint(next);
    retire(view_.owner);
    return;
  }
  if (back) {
    switch (view_.scene) {
      case RecoveryScene::Options:
        leaveOptions();
        return;
      case RecoveryScene::ExportConfirm:
      case RecoveryScene::ExportProgress:
      case RecoveryScene::ExportDone:
      case RecoveryScene::ExportFailed:
        scene(RecoveryScene::Options);
        return;
      default:
        retire(view_.owner);
        return;
    }
  }
  switch (view_.scene) {
    case RecoveryScene::Summary:
      if (second)
        scene(RecoveryScene::Options);
      else
        retire(view_.owner);
      break;
    case RecoveryScene::Empty:
      retire(view_.owner);
      break;
    case RecoveryScene::Options:
      if (second)
        leaveOptions();
      else
        scene(RecoveryScene::ExportConfirm);
      break;
    case RecoveryScene::ExportConfirm:
      if (!second)
        scene(RecoveryScene::Options);
      else {
        scene(RecoveryScene::ExportProgress);
        exporting_ = true;
        exportArmed_ = false;
      }
      break;
    case RecoveryScene::ExportProgress:
      scene(RecoveryScene::Options);
      exporting_ = false;
      break;
    case RecoveryScene::ExportDone:
      scene(RecoveryScene::Options);
      break;
    case RecoveryScene::ExportFailed:
      if (second)
        retire(view_.owner);
      else {
        scene(RecoveryScene::ExportProgress);
        exporting_ = true;
        exportArmed_ = false;
      }
      break;
    case RecoveryScene::BasicConfirm:
      if (second)
        retire(view_.owner);
      else if (ports_.basicAllowed && ports_.basicAllowed(ports_.context)) {
        view_.basic = true;
        scene(RecoveryScene::BasicActive);
      }
      break;
    case RecoveryScene::BasicActive:
      if (second)
        scene(RecoveryScene::Options);
      else
        retire(view_.owner);
      break;
    case RecoveryScene::ClearConfirm:
      if (!second) {
        retire(view_.owner);
        break;
      }
      {
        auto next = ledger_;
        next.reports[0] = {};
        for (unsigned i = 0; i < 4; ++i) next.reports[i] = next.reports[i + 1];
        next.reports[4] = {};
        if (checkpoint(next)) scene(view_.reports ? RecoveryScene::Summary : RecoveryScene::Empty);
      }
      break;
    case RecoveryScene::FirstRun: {
      auto next = ledger_;
      next.welcomed = true;
      if (!upgrading_) next.newsSeen = true;
      if (checkpoint(next)) retire(view_.owner);
    } break;
    case RecoveryScene::News: {
      auto next = ledger_;
      next.newsSeen = true;
      if (checkpoint(next)) retire(view_.owner);
    } break;
  }
}
}  // namespace booksync
