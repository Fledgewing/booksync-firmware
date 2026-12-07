#pragma once
inline unsigned networkControlStarts = 0;
inline bool networkControlReady = true;
struct FakeNetworkControl {
  bool begin() { ++networkControlStarts; return networkControlReady; }
};
inline FakeNetworkControl Network;
