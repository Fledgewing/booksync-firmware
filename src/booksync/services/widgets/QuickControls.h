// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "TimeProjection.h"
#include "booksync/interface/AccountView.h"
#include "booksync/interface/DeviceWidgets.h"
namespace booksync {
void projectQuickControls(DeviceSnapshot, DeviceResult, AccountView, TimeProjection, QuickControlsWidget&);
}
