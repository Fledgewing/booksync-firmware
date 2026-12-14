// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
inline bool controlReady = true;
inline unsigned networkControlStarts = 0;
struct FakeNetwork {
  bool begin() { ++networkControlStarts; return controlReady; }
};
inline FakeNetwork Network;
