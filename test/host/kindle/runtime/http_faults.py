"""Synthetic TLS + SOCKS server. No real service, credentials or DNS queries."""

import os, pathlib, socket, ssl, struct, subprocess, sys, tempfile, threading, time

binary, base = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="http-fixture-", dir=base) as temporary:
    root = pathlib.Path(temporary)
    key, cert = root / "key.pem", root / "cert.pem"
    # Runtime-only synthetic certificate, never a checked-in trust anchor.
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "rsa:2048",
            "-nodes",
            "-keyout",
            str(key),
            "-out",
            str(cert),
            "-days",
            "1",
            "-subj",
            "/CN=fixture.invalid",
            "-addext",
            "subjectAltName=DNS:fixture.invalid",
        ],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=True,
    )
    other = root / "other.pem"
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "rsa:2048",
            "-nodes",
            "-keyout",
            str(root / "other.key"),
            "-out",
            str(other),
            "-days",
            "1",
            "-subj",
            "/CN=untrusted.invalid",
        ],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=True,
    )
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)

    def exact(s, n):
        out = b""
        while len(out) < n:
            data = s.recv(n - len(out))
            if not data:
                raise EOFError()
            out += data
        return out

    for mode in [
        "success",
        "chunked",
        "redirect",
        "cross-origin",
        "truncated",
        "resume",
        "bad-range",
        "cancel",
        "tls-failure",
        "proxy-refused",
        "mid-cancel",
        "untrusted-ca",
        "wrong-host",
        "redirect-loop",
    ]:
        folder = root / mode
        folder.mkdir()
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen(4)
        listener.settimeout(4)
        port = listener.getsockname()[1]
        errors = []

        def server():
            try:
                hops = 4 if mode == "redirect-loop" else 2 if mode == "redirect" else 1
                for hop in range(hops):
                    client, _ = listener.accept()
                    client.settimeout(3)
                    with client:
                        assert exact(client, 3) == bytes([5, 1, 0])
                        client.sendall(bytes([5, 0]))
                        header = exact(client, 5)
                        assert header[:4] == bytes([5, 1, 0, 3])
                        assert exact(client, header[4]) == (
                            b"wrong.invalid"
                            if mode == "wrong-host"
                            else b"fixture.invalid"
                        )
                        exact(client, 2)
                        client.sendall(bytes([5, 0, 0, 1, 0, 0, 0, 0, 0, 0]))
                        if mode == "tls-failure":
                            client.sendall(b"not TLS")
                            continue
                        with context.wrap_socket(client, server_side=True) as tls:
                            request = b""
                            while not request.endswith(b"\r\n\r\n"):
                                request += exact(tls, 1)
                            assert b"Authorization: fixture\r\n" in request
                            if mode == "redirect-loop" or (
                                mode == "redirect" and hop == 0
                            ):
                                response = b"HTTP/1.1 302 Found\r\nLocation: /second\r\nContent-Length: 0\r\n\r\n"
                            elif mode == "cross-origin":
                                response = b"HTTP/1.1 302 Found\r\nLocation: https://other.invalid/file\r\nContent-Length: 0\r\n\r\n"
                            elif mode in ["resume", "bad-range"]:
                                assert (
                                    b"Range: bytes=3-\r\n" in request
                                    and b'If-Range: "fixture"\r\n' in request
                                )
                                start = b"3" if mode == "resume" else b"2"
                                response = (
                                    b'HTTP/1.1 206 Partial\r\nContent-Length: 3\r\nETag: "fixture"\r\nContent-Range: bytes '
                                    + start
                                    + b"-5/6\r\n\r\ndef"
                                )
                            elif mode == "chunked":
                                response = b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n3\r\ndef\r\n0\r\n\r\n"
                            elif mode == "mid-cancel":
                                tls.sendall(
                                    b"HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nabc"
                                )
                                time.sleep(0.3)
                                response = b"def"
                            elif mode == "truncated":
                                response = (
                                    b"HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nabc"
                                )
                            else:
                                response = b"HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nabcdef"
                            tls.sendall(response)
            except (
                TimeoutError,
                EOFError,
                ssl.SSLError,
                ConnectionResetError,
                BrokenPipeError,
            ):
                if mode not in [
                    "cancel",
                    "tls-failure",
                    "proxy-refused",
                    "mid-cancel",
                    "untrusted-ca",
                    "wrong-host",
                    "redirect-loop",
                ]:
                    errors.append("unexpected fixture disconnect")
            except Exception as error:
                errors.append(type(error).__name__)

        if mode == "proxy-refused":
            listener.close()
        thread = None
        if mode not in [
            "cancel",
            "proxy-refused",
            "mid-cancel",
            "untrusted-ca",
            "wrong-host",
            "redirect-loop",
        ]:
            thread = threading.Thread(target=server)
            thread.start()
        run = subprocess.run(
            [
                binary,
                str(other if mode == "untrusted-ca" else cert),
                "127.0.0.1",
                str(port),
                "https://wrong.invalid/file"
                if mode == "wrong-host"
                else "https://fixture.invalid/file",
                str(folder),
                mode,
            ],
            capture_output=True,
        )
        if thread:
            thread.join(5)
            assert not thread.is_alive()
        listener.close()
        assert run.returncode == 0, (mode, run.stderr.decode())
        assert not errors, (mode, errors)
print("14 synthetic HTTP/TLS/SOCKS scenarios passed")
