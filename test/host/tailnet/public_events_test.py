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
        if name == "wireguardif.c":
            assert sorted(int(n) for n in re.findall(r"tailnet_receive_fault\((\d)\);", generated)) == list(range(1, 7))
        # Private log sites remain subject to LOG_LOCAL_LEVEL=0, not enabled.
        assert "ESP_LOG" in generated
    expected = sorted(code for values in api["EVENTS"].values() for code in values.values())
    assert len(calls) == len(expected)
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
assert(!evaluated);
}
"""
    )
    (folder / "test.cpp").write_text(code)
    subprocess.run(
        ["c++", "-std=c++20", str(folder / "test.cpp"), "-o", str(folder / "test")],
        check=True,
    )
    subprocess.run([str(folder / "test")], check=True)
    assert sorted(int(re.search(r"\d+", call)[0]) for call in calls) == expected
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
    method = runpy.run_path(str(root / "tailnet/path_sources.py"))["method"]
    sink = method((root / "tailnet/shim/TailnetLog.cpp").read_text(), 'extern "C" void tailnet_receive_fault(')
    code = """#include <cassert>
unsigned logs=0; unsigned xTaskGetTickCount(){return 123;}
#define pdTICKS_TO_MS(n) (n)
int bounded_print(const char*,...){++logs;return 0;}
#define printf bounded_print
""" + sink + """
int main(){
 for(unsigned code=1;code<=6;++code)for(unsigned n=0;n<9;++n)tailnet_receive_fault(code);
 assert(logs==24);tailnet_receive_fault(0);tailnet_receive_fault(7);assert(logs==24);
}
"""
    (folder / "fault.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(folder / "fault.cpp"), "-o", str(folder / "fault")], check=True)
    subprocess.run([str(folder / "fault")], check=True)
print(
    "Compiled public events survive disabled private logs; arguments discarded; pin drift refused: PASS"
)
