// SPDX-License-Identifier: GPL-3.0-or-later
#include "AboutRuntime.h"

#include <AboutDiagnostics.h>
#include <I18n.h>
#include <Logging.h>

#include <cstdio>

#include "SupportInfoExport.h"
namespace booksync {
static_assert(unsigned(AboutField::Count) == unsigned(AboutDiagnostics::Field::Count));
void AboutRuntime::enterAboutRuntime() {
  snapshot_ = HalDeviceInfo::capture();
  status_ = {};
  status_.bookAvailable = SupportInfoExport::lastOpenedEpubAvailable();
}
AboutRow AboutRuntime::aboutRow(AboutField field) const {
  AboutRow row;
  row.field = field;
  const char* value =
      AboutDiagnostics::value(snapshot_, AboutDiagnostics::Field(field), row.value.data(), row.value.size());
  if (value && value != row.value.data()) std::snprintf(row.value.data(), row.value.size(), "%s", value);
  return row;
}
bool AboutRuntime::requestAboutExport(bool includeBook) {
  if (status_.exportState == AboutExportState::Pending || (includeBook && !status_.bookAvailable)) return false;
  includeBook_ = includeBook;
  status_.exportState = AboutExportState::Pending;
  return true;
}
bool AboutRuntime::workAboutRuntime() {
  if (status_.exportState != AboutExportState::Pending) return false;
  switch (SupportInfoExport::save(includeBook_)) {
    case SupportInfo::Result::Saved:
      status_.exportState = AboutExportState::Saved;
      break;
    case SupportInfo::Result::SavedBackupRetained:
      status_.exportState = AboutExportState::BackupRetained;
      break;
    case SupportInfo::Result::RecoveryRequired:
      status_.exportState = AboutExportState::RecoveryRequired;
      break;
    default:
      status_.exportState = AboutExportState::Failed;
      LOG_ERR("BSABOUT", "Support export failed");
      break;
  }
  includeBook_ = false;
  return true;
}
}  // namespace booksync
