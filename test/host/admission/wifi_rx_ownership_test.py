"""Retain a full TCP OOSEQ queue without starving the driver's next RX.

The SDK wlanif_input contract frees L2 on NULL; a successful pbuf owns it
until pbuf_free in the original esp_pbuf_allocate. Exercise both contracts,
then production's copy boundary, including allocator and copy failures.
"""

import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
with tempfile.TemporaryDirectory(prefix="booksync-wifi-rx-") as directory:
    d = Path(directory)
    (d / "lwip").mkdir()
    (d / "esp_netif.h").write_text(
        "#include <stddef.h>\ntypedef struct { int unused; } esp_netif_t;\nvoid esp_netif_free_rx_buffer(void*, void*);\n"
    )
    (d / "esp_netif_net_stack.h").write_text(
        "void esp_netif_free_rx_buffer(void*, void*);\n"
    )
    (d / "lwip/pbuf.h").write_text("""
#include <stddef.h>
#include <stdint.h>
typedef uint16_t u16_t;
#define PBUF_RAW 0
#define PBUF_RAM 0
#define ERR_OK 0
struct pbuf { unsigned char data[32]; void* l2; };
struct pbuf* pbuf_alloc(int, u16_t, int);
int pbuf_take(struct pbuf*, const void*, u16_t);
unsigned char pbuf_free(struct pbuf*);
""")
    (d / "test.c").write_text(r"""
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "esp_netif.h"
#include "lwip/pbuf.h"
struct pbuf* __wrap_esp_pbuf_allocate(esp_netif_t*, void*, size_t, void*);
static int held_driver, held_packets, fail_alloc, fail_copy;
static char buffers[4][32];
void tailnet_log_emit(const char* format, ...) { (void)format; }
void esp_netif_free_rx_buffer(void* n, void* b) {
  (void)n; assert(b); assert(held_driver > 0); --held_driver;
}
struct pbuf* pbuf_alloc(int l, u16_t len, int t) {
  (void)l; (void)t; assert(len <= 32);
  if (fail_alloc) return NULL;
  struct pbuf* p = calloc(1, sizeof(*p)); assert(p); ++held_packets; return p;
}
int pbuf_take(struct pbuf* p, const void* data, u16_t len) {
  if (fail_copy) return -1;
  memcpy(p->data, data, len); return ERR_OK;
}
unsigned char pbuf_free(struct pbuf* p) {
  if (p->l2) esp_netif_free_rx_buffer(NULL, p->l2);
  --held_packets; free(p); return 1;
}
static struct pbuf* receive(int copied) {
  if (held_driver == 4) return NULL;
  void* b = buffers[held_driver++]; memset(b, 0x5a, 32);
  struct pbuf* p;
  if (copied) p = __wrap_esp_pbuf_allocate(NULL, b, 32, b);
  else { // SDK esp_pbuf_allocate: custom pbuf_free owns the driver buffer.
    p = pbuf_alloc(PBUF_RAW, 32, PBUF_RAM); if (p) p->l2 = b;
  }
  // Actual wlanif_input's NULL-return cleanup contract.
  if (!p) esp_netif_free_rx_buffer(NULL, b);
  return p;
}
int main(void) {
  struct pbuf* queue[5];
  for (int i = 0; i < 4; ++i) { queue[i] = receive(0); assert(queue[i]); }
  assert(held_driver == 4 && !receive(0)); // Negative: missing TCP segment cannot enter.
  for (int i = 0; i < 4; ++i) pbuf_free(queue[i]);
  assert(!held_driver && !held_packets);
  for (int i = 0; i < 5; ++i) { queue[i] = receive(1); assert(queue[i]); }
  assert(!held_driver && held_packets == 5);
  memset(buffers, 0, sizeof buffers); // Driver may reuse storage immediately.
  for (int i = 0; i < 5; ++i) {
    for (int j = 0; j < 32; ++j) assert(queue[i]->data[j] == 0x5a);
    pbuf_free(queue[i]);
  }
  fail_alloc = 1; assert(!receive(1)); assert(!held_driver && !held_packets);
  fail_alloc = 0; fail_copy = 1;
  assert(!receive(1)); assert(!held_driver && !held_packets);
  fail_copy = 0;
  assert(!__wrap_esp_pbuf_allocate(NULL, buffers[0], 65536, buffers[0]));
  assert(!__wrap_esp_pbuf_allocate(NULL, NULL, 32, buffers[0]));
  assert(!held_driver && !held_packets);
}
""")
    subprocess.run(
        [
            "cc",
            "-std=c11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I",
            str(d),
            str(d / "test.c"),
            str(root / "tailnet/shim/TailnetWifiRx.c"),
            "-o",
            str(d / "test"),
        ],
        check=True,
    )
    subprocess.run([str(d / "test")], check=True)
print(
    "Wi-Fi RX ownership: retained queue, independent bytes, allocation/copy failure: PASS"
)
