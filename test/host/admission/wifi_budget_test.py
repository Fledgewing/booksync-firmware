"""Exercise the production radio configuration wrapper with each build column."""

import ast
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "tailnet/shim/TailnetWifiMem.c").read_text()
tree = ast.parse((root / "tailnet/tailnet_build.py").read_text())
switches = next(
    ast.literal_eval(n.value)
    for n in tree.body
    if isinstance(n, ast.Assign)
    and any(isinstance(t, ast.Name) and t.id == "SWITCHES" for t in n.targets)
)
for column in (0, 1):
    definitions = "\n".join(
        f"#define {name} {row[column]}"
        for name, row in switches.items()
        if name.startswith("TAILNET_WIFI_")
    )
    code = (
        "#include <cassert>\n#include <cstddef>\n"
        + definitions
        + r"""
#define TAILNET_STACK_LOG 0
#define TAILNET_WIFI_SMALL_BUFFERS 1
#define TAILNET_WIFI_PARKED_TIER (TAILNET_WIFI_PARKED_STATIC_RX > 0)
#define WIFI_INIT_CONFIG_MAGIC 123
#define MALLOC_CAP_INTERNAL 1
#define ESP_ERR_INVALID_STATE -1
using esp_err_t = int; using tailnet_service_job_t = int;
constexpr int TAILNET_JOB_NONE = 0;
bool permit = true, parked = false; int calls = 0;
bool warming = false;
bool tailnet_service_permitted() { return permit; }
bool tailnet_service_warming() { return warming; }
bool tailnet_display_park() { return parked; }
int tailnet_service_job() { return 2; }
void tailnet_log_emit(const char*, ...) {}
size_t heap_caps_get_free_size(int) { return 123456; }
struct wifi_init_config_t {
 int magic=123, static_rx_buf_num=10, dynamic_rx_buf_num=32, dynamic_tx_buf_num=32;
 int tx_buf_type=1, ampdu_tx_enable=1, ampdu_rx_enable=1, rx_ba_win=32, rx_mgmt_buf_num=10, nvs_enable=1;
};
wifi_init_config_t received;
int __real_esp_wifi_init(const wifi_init_config_t* cfg) { ++calls; if (cfg) received=*cfg; return 0; }
"""
    )
    start = source.index("typedef struct {")
    end = source.index("\n#if TAILNET_WIFI_ALLOC_COUNT", start)
    code += source[start:end]
    start = source.index("#if TAILNET_WIFI_SMALL_BUFFERS\nstatic int lower")
    code += source[start:]
    code += r"""
int main() {
 wifi_init_config_t config;
 assert(__wrap_esp_wifi_init(&config) == 0);
 assert(received.static_rx_buf_num == TAILNET_WIFI_STATIC_RX);
 assert(received.dynamic_rx_buf_num == TAILNET_WIFI_DYNAMIC_RX);
 assert(received.dynamic_tx_buf_num == TAILNET_WIFI_DYNAMIC_TX);
 assert(received.rx_ba_win <= received.dynamic_rx_buf_num && !received.ampdu_tx_enable);
 assert(received.ampdu_rx_enable && received.dynamic_rx_buf_num == 4);
 // At most two queued TX frames: do not spend the DMA reserve on a larger burst.
 assert(received.dynamic_tx_buf_num <= 2);
 assert(received.nvs_enable == 0 && config.static_rx_buf_num == 10);
 // Parking lends the framebuffer to catalog data; it is not extra radio RAM.
 parked = true;
 assert(__wrap_esp_wifi_init(&config) == 0);
 assert(received.static_rx_buf_num <= 2 && received.dynamic_rx_buf_num <= 4 && received.dynamic_tx_buf_num <= 2);
 assert(received.rx_mgmt_buf_num <= 3);
 permit = false;
 assert(__wrap_esp_wifi_init(&config) == ESP_ERR_INVALID_STATE && calls == 2);
 // A prepared owner's named control warm-up may init the driver, still capped.
 warming = true; parked = false;
 assert(__wrap_esp_wifi_init(&config) == 0 && calls == 3);
 assert(received.static_rx_buf_num <= 2 && received.dynamic_rx_buf_num <= 4 && received.dynamic_tx_buf_num <= 2);
}
"""
    with tempfile.TemporaryDirectory(prefix="emu012-wifi-") as directory:
        p = Path(directory)
        (p / "test.cpp").write_text(code)
        subprocess.run(
            ["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")],
            check=True,
        )
        subprocess.run([str(p / "test")], check=True)
print("Production C3/Pro Wi-Fi buffer caps, BA window, no NVS, lease refusal and control warm-up: PASS")
