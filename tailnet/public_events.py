"""Counted public event sites; private MicroLink logs stay compiled out."""

import re
from pathlib import Path

EVENTS = {
    "ml_derp.c": {
        "DERP read error: %d": 1,
        "DERP write failed": 2,
        "DERP reconnect requested (was %s)": 3,
        "DERP handshake complete, connected": 4,
        "DERP disconnected": 5,
        "DERP payload timeout at %d/%lu bytes": 7,
        "TLS read failed: -0x%04x": 8,
        "TLS write failed: -0x%04x": 9,
        "DERP reconnect attempt %d failed": 10,
        "DERP region %d read error: %d; closing it": 17,
        "DERP region %d write failed; closing it": 18,
        "DERP region %d idle; closing it": 19,
        "DERP region %d unreachable; using home region %d for now": 20,
        # The relay says the destination is not connected to it: the server's
        # node is on another relay region (or offline). Key bytes discarded.
        "DERP PeerGone: %02x%02x%02x%02x (len=%d)": 24,
    },
    "ml_wg_mgr.c": {"Direct path to %s expired, reverting to DERP": 6},
    "wireguardif.c": {
        "Handshake initiation accepted (responder): wg_idx=%u key=%02x%02x%02x%02x via %s:%u": 11,
        "Handshake complete (initiator): wg_idx=%u key=%02x%02x%02x%02x via %s:%u (sent via %s), rtt %lu ms": 12,
        "Handshake initiation rejected (unknown peer, bad keys or replayed timestamp)": 13,
        "Handshake response rejected (crypto check failed)": 14,
        "Handshake response dropped: no pending handshake for receiver_idx=%lu": 21,
        "Handshake initiation dropped: MAC check failed": 22,
        "Handshake response dropped: MAC check failed": 23,
    },
}


# Pinned ml_derp_queue_send evicts the OLDEST queued packet when the relay
# transmit queue is full, but it queues WireGuard handshakes at the FRONT, so
# a burst of DISCO pings evicts exactly the handshake that bringUpTunnel is
# waiting on (X4 Pro 0.12: txDrops 14 of 31 in the first 5 s, no handshake).
# Full queue: a handshake replaces the oldest packet and goes to the front; any
# other packet is the one dropped. Handshakes are never evicted by data.
QUEUE_FULL = """    /* Queue full - backpressure: drop oldest, retry up to 3 times */
    for (int i = 0; i < 3; i++) {
        ml_derp_tx_item_t dropped;
        if (xQueueReceive(ml->derp_tx_queue, &dropped, 0) == pdTRUE) {
            free(dropped.data);  /* Drop oldest */
            ml_derp_rate.tx_drops++;
        }
        if (xQueueSend(ml->derp_tx_queue, &item, 0) == pdTRUE) {
            derp_wake(ml);
            return ESP_OK;
        }
    }
"""
KEEP_HANDSHAKES = """    /* Queue full (tailnet/public_events.py): only a handshake displaces a
     * queued packet; anything else is dropped itself. */
    for (int i = 0; is_wg_handshake && i < 3; i++) {
        ml_derp_tx_item_t dropped;
        if (xQueueReceive(ml->derp_tx_queue, &dropped, 0) == pdTRUE) {
            free(dropped.data);
            ml_derp_rate.tx_drops++;
        }
        if (xQueueSendToFront(ml->derp_tx_queue, &item, 0) == pdTRUE) {
            derp_wake(ml);
            return ESP_OK;
        }
    }
"""


def keep_handshakes(text: str) -> str:
    if text.count(QUEUE_FULL) != 1:
        raise RuntimeError("MicroLink DERP queue policy anchor changed")
    return text.replace(QUEUE_FULL, KEEP_HANDSHAKES, 1)


def prepare(source: Path, output: Path) -> Path:
    text = source.read_text()
    if source.name == "ml_derp.c":
        # Only counters, never peer identifiers or library format arguments.
        rate = r'ESP_LOGI\(TAG, "Tunnel rate 10 s:[\s\S]*?\(unsigned long\)\(r.wg_us / 1000\)\);'
        text, count = re.subn(
            rate,
            "tailnet_public_rate(frx, ftx, r.rx_bytes, r.tx_bytes, r.udp_rx_bytes, "
            "r.rx_drops, r.tx_drops, r.udp_rx_drops, r.read_us, r.wg_us);",
            text,
        )
        if count != 1:
            raise RuntimeError("MicroLink public rate anchor changed")
        text = "extern void tailnet_public_rate(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);\n" + text
        text = keep_handshakes(text)
    for literal, event in EVENTS[source.name].items():
        # Discard the entire argument list, including private peer names. No
        # varargs are evaluated or forwarded to the fixed numeric sink.
        pattern = r'ESP_LOG[DIEW]\((?:TAG|WG_TAG),\s*"' + re.escape(literal) + r'"[^;]*\);'
        text, count = re.subn(pattern, f"tailnet_public_event({event});", text)
        if count != 1:
            raise RuntimeError("MicroLink public event anchor changed")
    text = "extern void tailnet_public_event(unsigned);\n" + text
    if source.name == "wireguardif.c":
        faults = {
            "// Could not locate valid keypair for remote index": 1,
            "// Authenticated but duplicate / replayed / too old (or the keypair": 3,
            "// After the current secure session is Reject-After-Time seconds old WireGuard will refuse": 4,
            'WG_DEBUG("[WG_RX_IP] netif->input() failed: %d, dropping", input_err);': 5,
        }
        for anchor, code in faults.items():
            if text.count(anchor) != 1:
                raise RuntimeError("MicroLink receive fault anchor changed")
            text = text.replace(anchor, f"tailnet_receive_fault({code});\n" + anchor, 1)
        anchor = "bool decrypt_ok = wireguard_decrypt_packet(in_place ? src : pbuf->payload, src, src_len, nonce, keypair);"
        if text.count(anchor) != 1:
            raise RuntimeError("MicroLink decrypt fault anchor changed")
        text = text.replace(anchor, anchor + "\nif (!decrypt_ok) tailnet_receive_fault(2);", 1)
        anchor = "peer = peer_lookup_by_receiver(device, msg_data->receiver);"
        if text.count(anchor) != 1:
            raise RuntimeError("MicroLink receiver fault anchor changed")
        text = text.replace(anchor, anchor + "\nif (!peer) tailnet_receive_fault(6);", 1)
        text = "extern void tailnet_receive_fault(unsigned);\n" + text
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
