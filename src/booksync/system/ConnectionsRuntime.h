// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
void connectionsTick();
#ifdef SIMULATOR
struct ConnectionWork;
struct ConnectionView;
// Synthetic device port; scenarios still drive Library, admission and the real
// worker/retirement path. Production builds cannot replace this port.
void connectionScenarioPort(bool (*)(const ConnectionWork&, ConnectionView&));
#endif
}  // namespace booksync
