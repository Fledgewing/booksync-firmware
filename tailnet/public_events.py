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
    },
    "ml_wg_mgr.c": {"Direct path to %s expired, reverting to DERP": 6},
    "wireguardif.c": {
        "Handshake initiation accepted (responder): wg_idx=%u key=%02x%02x%02x%02x via %s:%u": 11,
        "Handshake complete (initiator): wg_idx=%u key=%02x%02x%02x%02x via %s:%u (sent via %s), rtt %lu ms": 12,
        "Handshake initiation rejected (unknown peer, bad keys or replayed timestamp)": 13,
        "Handshake response rejected (crypto check failed)": 14,
    },
}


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
    for literal, event in EVENTS[source.name].items():
        # Discard the entire argument list, including private peer names. No
        # varargs are evaluated or forwarded to the fixed numeric sink.
        pattern = r'ESP_LOG[IEW]\((?:TAG|WG_TAG),\s*"' + re.escape(literal) + r'"[^;]*\);'
        text, count = re.subn(pattern, f"tailnet_public_event({event});", text)
        if count != 1:
            raise RuntimeError("MicroLink public event anchor changed")
    text = "extern void tailnet_public_event(unsigned);\n" + text
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
