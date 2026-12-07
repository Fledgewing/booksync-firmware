#pragma once
inline bool controlReady = true;
struct FakeNetwork {
  bool begin() { return controlReady; }
};
inline FakeNetwork Network;
