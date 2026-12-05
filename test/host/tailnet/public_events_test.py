"""Compile actual transformed event sites with all private logging disabled."""

from pathlib import Path
import re
import runpy
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
api = runpy.run_path(str(root / "tailnet/public_events.py"))
vendor = root / "tailnet/third_party/microlink/components/microlink/src"
with tempfile.TemporaryDirectory(prefix="emu012-public-events-") as temporary:
    folder = Path(temporary)
    calls = []
    for name in api["EVENTS"]:
        generated = api["prepare"](vendor / name, folder / name).read_text()
        calls += re.findall(r"tailnet_public_event\(\d+\);", generated)
        # Private log sites remain subject to LOG_LOCAL_LEVEL=0, not enabled.
        assert "ESP_LOG" in generated
    assert len(calls) == 10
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
assert(!evaluated && events.size()==10);
for(unsigned n=1;n<=10;++n)assert(events.count(n));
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
