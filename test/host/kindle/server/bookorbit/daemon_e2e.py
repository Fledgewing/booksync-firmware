"""Actual daemon + framed IPC + synthetic SOCKS/TLS backend; no real account."""

import hashlib, json, os, pathlib, signal, socket, ssl, struct, subprocess, sys, tempfile, threading, time

binary, base, product = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="d-", dir=base) as folder:
    root = pathlib.Path(folder)
    private = root / "p"
    managed = root / "m"
    private.mkdir(mode=0o700)
    managed.mkdir(mode=0o700)
    cert = root / "cert"
    key = root / "key"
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
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    listener = socket.socket()
    listener.bind(("127.0.0.1", 0))
    listener.listen(4)
    listener.settimeout(0.1)
    stop = threading.Event()
    errors = []
    seen = []

    def exact(s, n):
        data = b""
        while len(data) < n:
            part = s.recv(n - len(data))
            if not part:
                raise EOFError()
            data += part
        return data

    def backend():
        while not stop.is_set():
            try:
                c, _ = listener.accept()
            except TimeoutError:
                continue
            try:
                c.settimeout(3)
                with c:
                    assert exact(c, 3) == bytes([5, 1, 0])
                    c.sendall(bytes([5, 0]))
                    h = exact(c, 5)
                    assert (
                        h[:4] == bytes([5, 1, 0, 3])
                        and exact(c, h[4]) == b"fixture.invalid"
                    )
                    exact(c, 2)
                    c.sendall(bytes([5, 0, 0, 1, 0, 0, 0, 0, 0, 0]))
                    with context.wrap_socket(c, server_side=True) as tls:
                        request = b""
                        while not request.endswith(b"\r\n\r\n"):
                            request += exact(tls, 1)
                        path = request.split(b" ")[1]
                        seen.append(path)
                        assert b"x-auth-user: fixture-user\r\n" in request
                        assert (
                            b"x-auth-key: "
                            + hashlib.md5(b"fixture-password").hexdigest().encode()
                            + b"\r\n"
                            in request
                        )
                        if path == b"/api/v1/koreader/users/auth":
                            body = b"{}"
                        elif path.startswith(
                            b"/api/v1/koreader/plugin/catalog/manifest?"
                        ):
                            body = json.dumps(
                                {
                                    "items": [
                                        {
                                            "id": 7,
                                            "title": "Fixture book",
                                            "authors": ["Fixture author"],
                                            "formats": ["epub"],
                                            "files": [
                                                {
                                                    "id": 9,
                                                    "format": "epub",
                                                    "sizeBytes": 6,
                                                    "contentVersion": "fixture-revision",
                                                    "fileHash": hashlib.md5(
                                                        b"abcdef"
                                                    ).hexdigest(),
                                                    "downloadUrl": "/api/v1/koreader/plugin/catalog/files/9/download",
                                                }
                                            ],
                                        }
                                    ],
                                    "hasNext": False,
                                    "nextCursor": None,
                                    "restartRequired": False,
                                }
                            ).encode()
                        elif (
                            path == b"/api/v1/koreader/plugin/catalog/files/9/download"
                        ):
                            body = b"abcdef"
                        else:
                            body = b"{}"
                        tls.sendall(
                            b"HTTP/1.1 200 OK\r\nContent-Length: "
                            + str(len(body)).encode()
                            + b"\r\n\r\n"
                            + body
                        )
            except Exception as error:
                errors.append(type(error).__name__)

    worker = threading.Thread(target=backend)
    worker.start()
    identity = root / "identity"
    identity.write_bytes(b"synthetic-reader")
    identity.chmod(0o400)
    config = (
        "\n".join(
            [
                str(private),
                str(managed),
                str(identity),
                str(cert),
                "127.0.0.1",
                str(listener.getsockname()[1]),
            ]
        )
        + "\n"
    )

    def launch():
        process = subprocess.Popen(
            [binary],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        process.stdin.write(config.encode())
        process.stdin.close()
        for _ in range(100):
            if (private / "library.sock").exists():
                try:
                    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as probe:
                        probe.connect(str(private / "library.sock"))
                    break
                except OSError:
                    pass
            assert process.poll() is None, "daemon startup failed"
            time.sleep(0.02)
        return process

    def halt(process):
        process.send_signal(signal.SIGTERM)
        # Wake the single accept poll, without sending a command, to bound shutdown.
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as c:
                c.connect(str(private / "library.sock"))
        except OSError:
            pass
        process.wait(timeout=4)
        assert process.returncode == 0
        assert not process.stdout.read()

    def frame(command, epoch, body):
        deadline = int(time.monotonic() * 1000) + 5000
        return (
            struct.pack(
                "<4sHHIIQQQQ16sII",
                b"BSIP",
                1,
                command,
                len(body),
                0,
                1,
                epoch,
                0,
                deadline,
                bytes(16),
                0,
                0,
            )
            + body
        )

    def recv(c):
        h = struct.unpack("<4sHHIIQQQQ16sII", exact(c, 72))
        assert h[-2] == 0, (h[2], h[-2])
        return h, exact(c, h[3])

    def text(v):
        v = v.encode()
        return struct.pack("<H", len(v)) + v

    def call(command, body=b""):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as c:
            c.settimeout(6)
            c.connect(str(private / "library.sock"))
            c.sendall(frame(1, 0, text(product) + struct.pack("<Q", 4)))
            h, _ = recv(c)
            c.sendall(frame(command, h[6], body))
            return recv(c)[1]

    process = launch()
    try:
        assert call(17) == bytes([0, 0])
        call(
            16,
            text("https://fixture.invalid")
            + text("fixture-user")
            + text("fixture-password"),
        )
        assert call(17) == bytes([1, 1])
        query = call(18, struct.pack("<IH", 0, 12) + text("Fixture"))
        assert query[:3] == bytes([1, 0, 0])
        selection = query[3:11]
        detail = call(19, selection)
        assert b"Fixture book" in detail and b"Fixture author" in detail
        job = call(20, selection + bytes([0]))
        assert len(job) == 8
        for _ in range(100):
            status = call(21, job)
            if status[24] == 5:
                break
            assert status[24] in [2, 3, 4], status[24]
            time.sleep(0.02)
        else:
            raise AssertionError("download completion timeout")
        files = list(managed.glob("book-*.epub"))
        assert len(files) == 1 and files[0].read_bytes() == b"abcdef"
        assert not list(managed.glob("*.partial"))
        # Neither a password nor a usable sync key appears in any private file.
        for file in private.iterdir():
            if file.is_file():
                data = file.read_bytes()
                assert (
                    b"fixture-password" not in data
                    and hashlib.md5(b"fixture-password").hexdigest().encode()
                    not in data
                )
        halt(process)
        # Stale socket is validated and reused; vault restores with no new login.
        process = launch()
        assert call(17) == bytes([1, 1])
        halt(process)
        assert not errors, errors
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()
        stop.set()
        worker.join(4)
        listener.close()
print("daemon sign-in, browse/search, detail, verified download and restart passed")
