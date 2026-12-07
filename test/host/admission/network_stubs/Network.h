// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
struct FakeNetwork {
  bool begin() { return true; }
};
inline FakeNetwork Network;
