// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>
namespace booksync {
// Main task only, outside paint. Native activity/read controls remain owners.
void workBatteryCapture();
// Borrowed immutable native namespace; cached only, no storage work.
std::string_view batteryMeasurementDirectory();
// Called with renderer excluded before native SD shutdown; no extra wake/task.
void captureBatterySleep();
}  // namespace booksync
