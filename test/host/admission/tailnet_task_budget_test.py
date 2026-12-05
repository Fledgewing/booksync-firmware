"""Compile pinned MicroLink task descriptors; Pro keeps direct I/O and shared tunnel."""

import ast
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
base = root / "tailnet/third_party/microlink/components/microlink"
header = (base / "include/microlink_internal.h").read_text()
source = (base / "src/microlink.c").read_text()
start = header.index("#if ML_LITE_TASKS\n/* Only created")
end = header.index("#define ML_TASK_TUNNEL_PRIO", start)
macros = header[start:end]
start = source.index("    } tasks[] = {") + len("    } ")
end = source.index("\n    TaskHandle_t *handles[]", start)
initializer = source[start:end]
tree = ast.parse((root / "tailnet/tailnet_build.py").read_text())
switches = next(
    ast.literal_eval(n.value)
    for n in tree.body
    if isinstance(n, ast.Assign)
    and any(isinstance(t, ast.Name) and t.id == "SWITCHES" for t in n.targets)
)
assert switches["ML_LITE_TASKS"][1] == 1
assert switches["ML_LITE_NO_DIRECT"][1] == 0
sizes = []
for fused in (0, 1):
    code = (
        f"#define ML_LITE_TASKS {fused}\n#define ML_LITE_NO_DIRECT 0\n#define ML_TASK_APP_CORE 1\n"
        + macros
        + r"""
#include <cassert>
#include <cstdio>
#define ML_TASK_TUNNEL_PRIO ML_TASK_WG_MGR_PRIO
#define ML_TASK_TUNNEL_CORE ML_TASK_DERP_TX_CORE
#define ML_TASK_BIT_NET_IO 1
#define ML_TASK_BIT_DERP_TX 2
#define ML_TASK_BIT_COORD 4
#define ML_TASK_BIT_WG_MGR 8
void ml_net_io_task(){} void ml_tunnel_task(){} void ml_derp_tx_task(){} void ml_coord_task(){} void ml_wg_mgr_task(){}
struct Task { void(*entry)(); const char* name; unsigned bytes,priority,core,bits; };
Task """
        + initializer
        + r"""
int main(){
 unsigned bits=0,bytes=0; for(auto& task:tasks){bits|=task.bits;bytes+=task.bytes;}
 assert(bits==15); // Direct packets, relay, coordinator and WG management all remain.
 assert(sizeof(tasks)/sizeof(Task)==(ML_LITE_TASKS?3:4));
 printf("%u",bytes);
}
"""
    )
    with tempfile.TemporaryDirectory(prefix="emu012-tasks-") as directory:
        p = Path(directory)
        (p / "test.cpp").write_text(code)
        subprocess.run(
            ["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")],
            check=True,
        )
        sizes.append(int(subprocess.check_output([str(p / "test")])))
assert sizes[0] - sizes[1] == 17920
print(
    f"Production Pro task topology {sizes[0]} -> {sizes[1]} internal stack bytes; all service bits retained: PASS"
)
