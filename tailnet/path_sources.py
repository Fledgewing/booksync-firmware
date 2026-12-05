"""Keep path discovery/roaming separate from explicit session establishment."""

from pathlib import Path


def method(text, signature):
    start = text.index(signature)
    return text[start : text.index("\n}", start) + 2]


def prepare(source: Path, output: Path) -> Path:
    text = source.read_text()
    direct = method(text, "static void disco_apply_direct_path(")
    marker = "    if (up) return;"
    if direct.count(marker) != 1 or "wireguardif_connect(netif, wg_idx)" not in direct:
        raise RuntimeError("MicroLink direct path anchor changed")
    updated = (
        direct[: direct.index(marker)]
        + """    (void)now;
    // DISCO validates an endpoint, not application intent. Keep the endpoint
    // for a future explicit TCP/UDP handshake request; do not create sessions
    // (and cross-region relay connects) merely because a peer answered a ping.
}
"""
    )
    text = text.replace(direct, updated, 1)
    probes = method(text, "static void disco_periodic_probes(microlink_t *ml) {")
    anchor = "wireguardif_connect_derp(netif, (u8_t)p->wg_peer_index);"
    if probes.count(anchor) != 1:
        raise RuntimeError("MicroLink relay roam anchor changed")
    replacement = """// A valid session survives a transport change. Clear both
                        // current and future endpoints without resetting keys,
                        // counters, handshake attempts or initiation timers.
                        ip_addr_t relay_endpoint = IPADDR4_INIT(0);
                        wireguardif_set_endpoint(netif, (u8_t)p->wg_peer_index, &relay_endpoint, 0);"""
    updated_probes = probes.replace(anchor, replacement, 1).replace(
        "Re-initiate DERP handshake only if we have an active WG session.",
        "Roam an active session to DERP without another handshake.",
    )
    text = text.replace(probes, updated_probes, 1)
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
