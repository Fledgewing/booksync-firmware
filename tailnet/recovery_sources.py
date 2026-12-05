"""Restore WireGuard's recovery handshake after unanswered outbound data."""

from pathlib import Path


def replace_once(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise RuntimeError("MicroLink unanswered-data timer anchor changed")
    return text.replace(anchor, replacement, 1)


def prepare(source: Path, output: Path) -> Path:
    text = source.read_text()
    # The pinned implementation initializes but never otherwise accesses the
    # keypair's last_tx field. Reuse that storage for the first unanswered data
    # attempt; no peer ABI, task, timer allocation or internal-heap cost.
    if "keypair->last_tx" in text or "curr_keypair.last_tx" in text:
        raise RuntimeError("MicroLink keypair last_tx ownership changed")
    text = replace_once(
        text,
        "\t\twg_peer_dest_get(peer, &dest);",
        """        // Arm once: retransmissions must not postpone silent-peer recovery.
        // Existing unused keypair.last_tx stores this pending-data timestamp.
        // This runs under the same state lock as keypair selection/replacement.
        if (unpadded_len && !peer->curr_keypair.last_tx) {
            uint32_t sent_at = wireguard_sys_now();
            peer->curr_keypair.last_tx = sent_at ? sent_at : 1;
        }
\t\twg_peer_dest_get(peer, &dest);""",
    )
    text = replace_once(
        text,
        "\t\t\t\t\t\tpeer->last_rx = now;",
        """\t\t\t\t\t\tpeer->last_rx = now;
                        // Any authenticated inbound transport (including a
                        // keepalive) proves liveness and cancels recovery.
                        peer->curr_keypair.last_tx = 0;
                        peer->prev_keypair.last_tx = 0;
                        peer->next_keypair.last_tx = 0;""",
    )
    text = replace_once(
        text,
        "\t\tif (peer->send_handshake) {",
        """        // WireGuard's new-handshake timer: outbound data without an
        // authenticated reply for KEEPALIVE_TIMEOUT + REKEY_TIMEOUT.
        // Keep the normal handshake spacing, key lifetimes and attempt caps.
        if (peer->curr_keypair.last_tx &&
            wireguard_expired(peer->curr_keypair.last_tx, KEEPALIVE_TIMEOUT + REKEY_TIMEOUT)) {
            peer->curr_keypair.last_tx = 0;
            peer->send_handshake = true;
            tailnet_public_event(15);
        }
\t\tif (peer->send_handshake) {""",
    )
    text = "extern void tailnet_public_event(unsigned);\n" + text
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
