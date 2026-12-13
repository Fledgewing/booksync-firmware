"""The reader parses no subnet routes, yet still refuses any it is given.

Runs the patched routes block of the pinned microlink.c (route_sources.py)
with and without a subnet router.
"""
import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
api = runpy.run_path(str(root / "tailnet/route_sources.py"))
pinned = (root / "tailnet/third_party/microlink/components/microlink/src/microlink.c").read_text()
patched = api["no_routes_source"](pinned)
a = patched.index("    const char *routes = config->advertise_routes;")
b = patched.index("    ml->route_count = (uint8_t)nroutes;")
block = patched[a:b]
assert "ml_routes_parse" not in block.split("#else")[1], "the reader build must not parse routes"
try:
    api["no_routes_source"](pinned.replace("ml_routes_parse6(", "ml_routes_parse_v6("))
    raise AssertionError("route_sources.py must fail closed on source drift")
except ValueError:
    pass

program = r'''
#include <assert.h>
#include <stddef.h>
#include <string.h>
#define ML_MAX_ROUTES 8
#define ESP_LOGE(...) ((void)0)
#define CONFIG_ML_ADVERTISE_ROUTES ""
typedef struct { int len; } ml_route_t;
typedef struct { int len; } ml_route6_t;
typedef struct { ml_route_t routes[8]; ml_route6_t routes6[8]; } ctx_t;
typedef struct { const char *advertise_routes; } cfg_t;
static int parsed;
int ml_routes_parse(const char *s, ml_route_t *o, int m) { (void)o; (void)m; ++parsed; return s[0] ? 1 : 0; }
int ml_routes_parse6(const char *s, ml_route6_t *o, int m) { (void)s; (void)o; (void)m; return 0; }
static void ml_ctx_free(ctx_t *ml) { (void)ml; }
static ctx_t *init(const cfg_t *config) {
    static ctx_t storage; ctx_t *ml = &storage;
''' + block + r'''
    return ml;
}
int main(void) {
    cfg_t none = {NULL}, empty = {""}, some = {"10.0.0.0/8"};
    assert(init(&none) && init(&empty));
#ifdef CONFIG_ML_SUBNET_ROUTER
    assert(init(&some) && parsed == 3);  /* a router parses and keeps them */
#else
    assert(!init(&some) && parsed == 0); /* the reader refuses them unparsed */
#endif
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="route-sources-") as temporary:
    folder = Path(temporary)
    (folder / "routes.c").write_text(program)
    for flags in ([], ["-DCONFIG_ML_SUBNET_ROUTER"]):
        subprocess.run(["cc", "-std=c11", "-UNDEBUG", *flags, str(folder / "routes.c"), "-o", str(folder / "routes")], check=True)
        subprocess.run([str(folder / "routes")], check=True)
print("Reader build: no route parsing, routes still refused; subnet router unchanged PASS")
