#include <cassert>

#include "TailnetSessionWindow.h"
int main() {
  using tailnet::remaining;
  assert(remaining(1000, 6000) == 25000);
  assert(remaining(1000, 19000) == 12000);  // late handshake remains admissible
  assert(remaining(1000, 31000) == 0);
  assert(remaining(1000, 32000) == 0);
  assert(remaining(0xfffffff0u, 0x10u) == 29968);
}
