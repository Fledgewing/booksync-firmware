"""Compile actual transformed event sites with all private logging disabled."""

import re
import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
api = runpy.run_path(str(root / "tailnet/public_events.py"))
vendor = root / "tailnet/third_party/microlink/components/microlink/src"
with tempfile.TemporaryDirectory(prefix="emu012-public-events-") as temporary:
    folder = Path(temporary)
    calls = []
    for name in api["EVENTS"]:
        source = vendor / name if name != "wireguardif.c" else vendor.parent / "components/wireguard_lwip/src" / name
        generated = api["prepare"](source, folder / name).read_text()
        calls += re.findall(r"tailnet_public_event\(\d+\);", generated)
        if name == "ml_derp.c":
            assert generated.count("tailnet_public_rate(frx, ftx,") == 1
            assert '"Tunnel rate 10 s:' not in generated
        # Private log sites remain subject to LOG_LOCAL_LEVEL=0, not enabled.
        assert "ESP_LOG" in generated
    assert len(calls) == 14
    code = (
        """#include <cassert>
#include <set>
unsigned evaluated=0; std::set<unsigned> events;
void tailnet_public_event(unsigned code){events.insert(code);}
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
int main(){
ESP_LOGI("ml_coord", "server_url=%s userkey=%s", ++evaluated, ++evaluated);
"""
        + "\n".join(calls)
        + """
assert(!evaluated && events.size()==14);
for(unsigned n=1;n<=14;++n)assert(events.count(n));
}
"""
    )
    (folder / "test.cpp").write_text(code)
    subprocess.run(
        ["c++", "-std=c++20", str(folder / "test.cpp"), "-o", str(folder / "test")],
        check=True,
    )
    subprocess.run([str(folder / "test")], check=True)
    bad = folder / "bad/ml_derp.c"
    bad.parent.mkdir()
    bad.write_text(
        (vendor / bad.name)
        .read_text()
        .replace("DERP read error: %d", "changed event", 1)
    )
    try:
        api["prepare"](bad, folder / "must-not-build.c")
        raise AssertionError("pin drift accepted")
    except RuntimeError:
        pass
print(
    "Compiled public events survive disabled private logs; arguments discarded; pin drift refused: PASS"
)
