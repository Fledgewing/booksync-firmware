# SPDX-License-Identifier: GPL-3.0-or-later
"""Build-only: the reader is never a subnet router, so it parses no routes.

MicroLink parses CONFIG_ML_ADVERTISE_ROUTES at init and then refuses any route
when CONFIG_ML_SUBNET_ROUTER is off, which it always is here. The two parsers
(about 1 KB of flash) only ever see "". Without a subnet router, reject a
non-empty value at the same check instead, unparsed. Fails closed if the
pinned source changes.
"""

PARSE = (
    "    int nroutes = ml_routes_parse(routes, ml->routes, ML_MAX_ROUTES);\n"
    "    int nroutes6 = ml_routes_parse6(routes, ml->routes6, ML_MAX_ROUTES);\n"
)
REFUSAL = "#ifndef CONFIG_ML_SUBNET_ROUTER\n    if (nroutes > 0 || nroutes6 > 0) {"


def no_routes_source(source):
    if source.count(PARSE) != 1 or source.count(REFUSAL) != 1:
        raise ValueError("Pinned MicroLink route parsing changed; review route_sources.py")
    return source.replace(PARSE, (
        "#ifdef CONFIG_ML_SUBNET_ROUTER\n" + PARSE + "#else\n"
        "    /* No subnet router: any route is refused below, so none is parsed. */\n"
        "    int nroutes = routes && routes[0] ? 1 : 0, nroutes6 = 0;\n"
        "#endif\n"))
