"""A full relay transmit queue must never evict a queued WireGuard handshake.

X4 Pro 0.12 device log: 14 of 31 relay packets dropped in the first 5 s after
the relay connected, no handshake completed, and every Tailscale connection
ended in "Host is unreachable". The pinned ml_derp_queue_send puts handshakes at
the front of the queue and, when full, drops from the front: a DISCO burst
evicts exactly the handshake. Compile the real function, pinned and patched.
"""

import re
import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
api = runpy.run_path(str(root / "tailnet/public_events.py"))
source = root / "tailnet/third_party/microlink/components/microlink/src/ml_derp.c"

HARNESS = r"""
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#define malloc(n) static_cast<uint8_t *>(std::malloc(n))
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_TIMEOUT 0x107
#define pdTRUE 1
#define DERP_FRAME_SEND_PACKET 0x04
#define ML_LITE_RX_ONEBUF 0
struct ml_derp_tx_item_t { uint8_t *data; size_t len; uint8_t frame_type; uint16_t region; bool framed; uint8_t dest_pubkey[32]; };
struct Queue { std::deque<ml_derp_tx_item_t> items; size_t depth = 8; };
struct microlink_t { Queue *derp_tx_queue; };
struct { unsigned tx_drops; } ml_derp_rate;
static int xQueueSend(Queue *q, const ml_derp_tx_item_t *i, int) {
  if (q->items.size() >= q->depth) return 0; q->items.push_back(*i); return 1; }
static int xQueueSendToFront(Queue *q, const ml_derp_tx_item_t *i, int) {
  if (q->items.size() >= q->depth) return 0; q->items.push_front(*i); return 1; }
static int xQueueReceive(Queue *q, ml_derp_tx_item_t *i, int) {
  if (q->items.empty()) return 0; *i = q->items.front(); q->items.pop_front(); return 1; }
static void derp_wake(microlink_t *) {}
static uint16_t derp_region_of_peer(microlink_t *, const uint8_t *) { return 0; }
FUNCTION
static bool handshakeQueued(Queue &q) {
  for (auto &i : q.items) if (i.data[0] == 0x01) return true;
  return false;
}
int main() {
  Queue q; microlink_t ml{&q}; uint8_t key[32] = {};
  uint8_t handshake[148] = {0x01}, disco[64] = {'T', 'S', 0xf0, 0x9f};
  // The handshake bringUpTunnel asked for, then a DISCO round to many peers
  // before the shared relay/WireGuard task drains the queue.
  ml_derp_queue_send(&ml, key, handshake, sizeof(handshake));
  for (int i = 0; i < 16; ++i) ml_derp_queue_send(&ml, key, disco, sizeof(disco));
  assert(q.items.size() == q.depth);
  assert(handshakeQueued(q));
  assert(q.items.front().data[0] == 0x01);  // still sent first
  // A full queue still admits a new handshake (the newest one supersedes).
  ml_derp_queue_send(&ml, key, handshake, sizeof(handshake));
  assert(q.items.front().data[0] == 0x01);
  return 0;
}
"""


def function(text: str) -> str:
    start = text.index("esp_err_t ml_derp_queue_send(")
    end = text.index("\n}\n", start) + 3
    return text[start:end]


def run(body: str) -> int:
    with tempfile.TemporaryDirectory(prefix="derp-queue-") as directory:
        folder = Path(directory)
        (folder / "test.cpp").write_text(HARNESS.replace("FUNCTION", body))
        subprocess.run(["c++", "-std=c++20", "-w", str(folder / "test.cpp"), "-o", str(folder / "test")], check=True)
        return subprocess.run([str(folder / "test")], stderr=subprocess.DEVNULL).returncode


with tempfile.TemporaryDirectory(prefix="derp-queue-src-") as directory:
    patched = api["prepare"](source, Path(directory) / "ml_derp.c").read_text()
pinned = source.read_text()
assert re.search(r"only a handshake displaces", patched)
assert run(function(patched)) == 0, "patched queue evicted a handshake"
assert run(function(pinned)) != 0, "pinned queue no longer evicts handshakes; drop the patch"
print("relay queue keeps handshakes: ok")
