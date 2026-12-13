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
        "\tWG_DEBUG(\"[WG] update_peer_addr: %s:%u\", ipaddr_ntoa(addr), port);",
        """    // Tailscale direct paths require a round trip proved by DISCO.
    // An authenticated packet proves who sent it, not that our outbound
    // packets can reach its source through this NAT. Do not bypass the
    // manager's trust/expiry record with an independently learned endpoint.
    if (!peer->connect_port || peer->connect_port != port ||
        !ip_addr_cmp(&peer->connect_ip, addr)) return;
\tWG_DEBUG("[WG] update_peer_addr: %s:%u", ipaddr_ntoa(addr), port);""",
    )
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
            // Repair a silent direct path over the relay. The manager retains
            // its discovery candidates and may validate a direct path again.
            if (!ip_addr_isany(&peer->ip)) tailnet_public_event(16);
            ip_addr_set_any(false, &peer->ip);
            ip_addr_set_any(false, &peer->connect_ip);
            peer->port = peer->connect_port = 0;
            tailnet_public_event(15);
        }
\t\tif (peer->send_handshake) {""",
    )
    text = "extern void tailnet_public_event(unsigned);\n" + text
    # A keypair that is valid by our clock may already be gone at the peer
    # (its Reject-After-Time ran on its own clock, it restarted, ...). The
    # peer then drops our data silently and only the 15 s unanswered-data
    # timer above notices: as long as a TCP connect timeout. Expose when the
    # peer last proved it holds a session with us, and a way to ask it again.
    if "wireguardif_peer_quiet_ms" in text:
        raise RuntimeError("MicroLink peer liveness helpers changed")
    text += """
/* Milliseconds since `peer` last proved it holds a session with us: an
 * authenticated transport packet (keepalives included), or a handshake that
 * made our current or next keypair (an initiation from it, or its response).
 * UINT32_MAX if there is no such proof. Caller holds the state lock. */
static uint32_t tailnet_peer_quiet(const struct wireguard_peer *peer, uint32_t now) {
    uint32_t quiet = UINT32_MAX;
    if (peer->last_rx) quiet = now - peer->last_rx;
    if (peer->curr_keypair.valid && now - peer->curr_keypair.keypair_millis < quiet)
        quiet = now - peer->curr_keypair.keypair_millis;
    if (peer->next_keypair.valid && now - peer->next_keypair.keypair_millis < quiet)
        quiet = now - peer->next_keypair.keypair_millis;
    return quiet;
}

/* Ask the peer to prove the session again: a new handshake at the timer's
 * next tick (normal REKEY_TIMEOUT spacing). Arm the unanswered-data timer as
 * data would, so a silent direct path still falls back to the relay. Caller
 * holds the state lock. */
static void tailnet_peer_reprove(struct wireguard_peer *peer) {
    peer->send_handshake = true;
    if (!peer->curr_keypair.last_tx) {
        uint32_t sent_at = wireguard_sys_now();
        peer->curr_keypair.last_tx = sent_at ? sent_at : 1;
    }
}

uint32_t wireguardif_peer_quiet_ms(struct netif *netif, u8_t peer_index) {
    struct wireguard_peer *peer;
    if (!netif || !netif->state || wireguardif_lookup_peer(netif, peer_index, &peer) != ERR_OK) return UINT32_MAX;
    wg_state_lock();
    uint32_t quiet = tailnet_peer_quiet(peer, wireguard_sys_now());
    wg_state_unlock();
    return quiet;
}

void wireguardif_peer_reprove(struct netif *netif, u8_t peer_index) {
    struct wireguard_peer *peer;
    if (!netif || !netif->state || wireguardif_lookup_peer(netif, peer_index, &peer) != ERR_OK) return;
    wg_state_lock();
    tailnet_peer_reprove(peer);
    wg_state_unlock();
}
"""
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
