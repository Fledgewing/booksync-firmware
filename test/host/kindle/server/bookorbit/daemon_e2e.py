"""Actual daemon + framed IPC + synthetic SOCKS/TLS backend; no real account."""

import hashlib, json, os, pathlib, signal, socket, ssl, struct, subprocess, sys, tempfile, threading, time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "runtime"))
from literal import decode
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
    progress_writes = []
    remote_progress = dict(percentage=0.1, progress="initial-native-locator", timestamp=1699999999)
    drop_next_progress_reply = threading.Event()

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
                        method, path = request.split(b" ")[:2]
                        length = next((int(line.split(b":",1)[1]) for line in request.split(b"\r\n") if line.lower().startswith(b"content-length:")),0)
                        request_body = exact(tls,length) if length else b""
                        seen.append(path)
                        assert b"x-auth-user: fixture-user\r\n" in request
                        assert (
                            b"x-auth-key: "
                            + hashlib.md5(b"fixture-password").hexdigest().encode()
                            + b"\r\n"
                            in request
                        )
                        if path == b"/api/v1/koreader/syncs/progress" and method == b"PUT":
                            update = json.loads(request_body)
                            assert update["document"] == hashlib.md5(b"abcdef").hexdigest()
                            assert len(update["device_id"]) == 64
                            assert update["device"] == "BookSync"
                            progress_writes.append(update)
                            remote_progress.clear(); remote_progress.update(update)
                            if drop_next_progress_reply.is_set():
                                drop_next_progress_reply.clear()
                                continue
                            body = json.dumps(dict(timestamp=update["timestamp"])).encode()
                        elif path.startswith(b"/api/v1/koreader/syncs/progress/"):
                            body = json.dumps(remote_progress).encode()
                        elif path == b"/api/v1/koreader/users/auth":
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
            c.sendall(frame(1, 0, text(product) + struct.pack("<Q", 8)))
            h, _ = recv(c)
            c.sendall(frame(command, h[6], body))
            return recv(c)[1]

    def library(kind, op=None, args=None, expected_error=None):
        request = {"kind": kind}
        if kind == "read":
            request["requests"] = [dict(op=op, limit=12, bytes=16384, **(args or {}))]
        elif kind == "command":
            request.update(op=op, args=args or {})
        body = call(32, json.dumps(request).encode())
        if kind == "read":
            count, size = struct.unpack("<HI", body[:6])
            assert count == 1 and size == len(body)-6
            body = body[6:]
        result = decode(body)
        assert result.get("error") == expected_error, result.get("error")
        return result

    process = launch()
    try:
        assert library("state")["signedIn"] is False
        library("command", "login.save", dict(kind="sync",server="https://fixture.invalid", username="fixture-user", password="fixture-password"))
        state = library("state")
        assert state["sync"]["available"] is True
        library("command", "catalog.control", dict(owner=state["owner"], action="full", manual=True))
        query = library("read", "window", dict(query={"text": "Fixture"}))
        assert len(query["items"]) == 1
        selection = query["items"][0]["key"]
        detail = library("read", "book", dict(key=selection))
        assert detail["items"][0]["title"] == "Fixture book"
        choice = library("command", "catalog.action", dict(owner=state["owner"], action="download.prepare", key=selection))["items"][0]
        job = library("command", "catalog.action", dict(owner=state["owner"], action="download.start", key=selection, **choice))
        for _ in range(100):
            status = library("command", "catalog.action", dict(owner=state["owner"], action="download.status", id=job["id"]))
            if status["state"] == "complete":
                break
            assert status["state"] == "running"
            time.sleep(0.02)
        else:
            raise AssertionError("download completion timeout")
        files = list(managed.glob("book-*.epub"))
        assert len(files) == 1 and files[0].read_bytes() == b"abcdef"
        assert not list(managed.glob("*.partial"))
        assert library("read", "reader", dict(path=str(files[0])))["items"][0]["local_path"] == str(files[0])
        document = hashlib.md5(b"abcdef").hexdigest()
        library("command", "sync.activate", dict(quiesced=True, epoch="fixture-native-reader", path=str(files[0])))
        capture = dict(document=document, path=str(files[0]), position="/body/DocFragment[1]/body/p[7].0", percentage=0.4,
                       captured_at=1700000010, moment="close", online=False)
        assert library("command", "sync.capture", capture)["queued"] is True
        assert library("command", "sync.drain")["remaining"] == 0
        assert len(progress_writes) == 1
        assert progress_writes[0]["progress"] == capture["position"]
        read_progress = library("command", "sync.read", dict(document=document))
        assert read_progress["position"] == capture["position"] and read_progress["timestamp"] == 1700000010
        assert "at" not in read_progress
        # Closing after a confirmed save captures the same native place again.
        # This fresh no-op must retire without another PUT or blocking the queue.
        same = dict(capture, captured_at=1700000011)
        assert library("command", "sync.capture", same)["queued"] is True
        assert library("command", "sync.drain")["remaining"] == 0
        assert len(progress_writes) == 1
        # The server commits the next PUT but deliberately loses its reply.
        capture.update(position="/body/DocFragment[1]/body/p[8].0", percentage=0.5, captured_at=1700000020)
        library("command", "sync.capture", capture)
        drop_next_progress_reply.set()
        assert library("command", "sync.drain", expected_error="uncertain")["remaining"] == 1
        assert len(progress_writes) == 2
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
        assert library("state")["sync"]["available"] is True
        recovered = library("command", "catalog.action", dict(owner=state["owner"], action="download.status", id=job["id"]))
        assert recovered["state"] == "complete" and recovered["id"] == job["id"]
        assert library("read", "reader", dict(path=str(files[0])))["items"][0]["local_path"] == str(files[0])
        library("command", "sync.activate", dict(quiesced=True, epoch="fixture-native-restarted"))
        assert library("command", "sync.drain", expected_error="uncertain")["remaining"] == 1
        assert len(progress_writes) == 2  # GET equality never becomes commit proof.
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
