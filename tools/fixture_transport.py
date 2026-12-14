#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Bounded connection reuse for the external synthetic server kit; no retries."""
import http.client
import json
import threading
import time
import urllib.parse

_local = threading.local()


def request(method, url, headers=None, payload=None, data=None, timeout=30):
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme != "http" or parsed.hostname not in ("localhost", "127.0.0.1", "::1"):
        raise ValueError("synthetic loopback transport required")
    # The shape seed used Connection: close for every upload. Repeated forwarded
    # connections failed with a malformed status at upload 7,912. Keep this
    # client connection until the server closes it; never replay an uncertain POST.
    headers = {k: v for k, v in (headers or {}).items() if k.lower() != "connection"}
    if payload is not None:
        data = json.dumps(payload).encode()
        headers["Content-Type"] = "application/json"
    origin = (parsed.hostname, parsed.port)
    kept = getattr(_local, "kept", None)
    if kept and (kept[0] != origin or time.monotonic() - kept[2] >= 2):
        kept[1].close()
        kept = None
    connection = kept[1] if kept else http.client.HTTPConnection(*origin, timeout=timeout)
    connection.timeout = timeout
    if connection.sock is not None:
        connection.sock.settimeout(timeout)
    try:
        target = urllib.parse.urlunsplit(("", "", parsed.path or "/", parsed.query, ""))
        connection.request(method, target, data, headers)
        response = connection.getresponse()
        status, body = response.status, response.read()
        if response.will_close:
            connection.close()
            _local.kept = None
        else:
            _local.kept = (origin, connection, time.monotonic())
        return status, body
    except BaseException:
        connection.close()
        _local.kept = None
        raise


def install(kit):
    kit.request = request
