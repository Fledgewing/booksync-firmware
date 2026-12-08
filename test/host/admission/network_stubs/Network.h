// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
inline bool controlReady = true;
struct FakeNetwork {
  bool begin() { return controlReady; }
};
inline FakeNetwork Network;
