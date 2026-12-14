#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import socket
import sys
import threading
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import fixture_transport as transport

class FixtureTransport(unittest.TestCase):
    def setUp(self):
        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"
            def setup(self):
                super().setup()
                self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            def log_message(self, *_): pass
            def do_POST(self):
                self.rfile.read(int(self.headers.get("Content-Length", 0)))
                self.server.posts += 1
                if self.path == "/cut":
                    self.connection.shutdown(socket.SHUT_RDWR)
                    self.connection.close()
                    return
                body = b"{}"
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
        class Server(ThreadingHTTPServer):
            daemon_threads = True
            def get_request(self):
                value = super().get_request()
                self.connections += 1
                return value
        self.server = Server(("localhost", 0), Handler)
        self.server.connections = self.server.posts = 0
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.url = "http://localhost:" + str(self.server.server_address[1])
    def tearDown(self):
        kept = getattr(transport._local, "kept", None)
        if kept: kept[1].close()
        transport._local.kept = None
        self.server.shutdown(); self.server.server_close(); self.thread.join()
    def test_many_uploads_share_one_drained_connection(self):
        for _ in range(1000):
            self.assertEqual(transport.request("POST", self.url + "/upload", {"Connection": "close"}, data=b"synthetic"), (200, b"{}"))
        self.assertEqual(self.server.posts, 1000)
        self.assertEqual(self.server.connections, 1)
    def test_uncertain_upload_is_not_retried(self):
        with self.assertRaises(http.client.RemoteDisconnected):
            transport.request("POST", self.url + "/cut", data=b"synthetic")
        self.assertEqual(self.server.posts, 1)
        self.assertIsNone(getattr(transport._local, "kept", None))
    def test_real_origin_is_refused_before_connect(self):
        with self.assertRaises(ValueError): transport.request("GET", "https://example.invalid")

if __name__ == "__main__": unittest.main()
