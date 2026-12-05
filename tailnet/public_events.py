"""Counted public event sites; private MicroLink logs stay compiled out."""

from pathlib import Path
import re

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
}


def prepare(source: Path, output: Path) -> Path:
    text = source.read_text()
    for literal, event in EVENTS[source.name].items():
        # Discard the entire argument list, including private peer names. No
        # varargs are evaluated or forwarded to the fixed numeric sink.
        pattern = r'ESP_LOG[IEW]\(TAG,\s*"' + re.escape(literal) + r'"[^;]*\);'
        text, count = re.subn(pattern, f"tailnet_public_event({event});", text)
        if count != 1:
            raise RuntimeError("MicroLink public event anchor changed")
    text = "extern void tailnet_public_event(unsigned);\n" + text
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != text:
        output.write_text(text)
    return output
