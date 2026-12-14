# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline synthetic server and local pairing service for the desktop reader gate.

All server protocol lives in this test adapter, never in the app or Lua driver.
No captured identities, credentials or network state are accepted.
"""
import hashlib
import io
import json
from pathlib import Path
import socket
import ssl
import struct
import subprocess
import threading
import zipfile


def epub():
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w', compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        z.writestr('META-INF/container.xml', '<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        z.writestr('book.opf', '<package version="2.0" unique-identifier="id" xmlns="http://www.idpf.org/2007/opf"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="id">booksync-fixture</dc:identifier><dc:title>Fixture journey</dc:title><dc:creator>Fixture author</dc:creator><dc:language>en</dc:language></metadata><manifest><item id="text" href="text.xhtml" media-type="application/xhtml+xml"/><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/></manifest><spine toc="ncx"><itemref idref="text"/></spine></package>')
        z.writestr('toc.ncx', '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head/><docTitle><text>Fixture journey</text></docTitle><navMap><navPoint id="one" playOrder="1"><navLabel><text>Journey</text></navLabel><content src="text.xhtml"/></navPoint></navMap></ncx>')
        z.writestr('text.xhtml', '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Fixture journey</title></head><body><h1>Fixture journey</h1>' + ''.join('<p>Chapter %d. A reader follows a quiet path through a synthetic library. This book exists only for an offline test. The path continues over the hill and into the next valley.</p>' % n for n in range(240)) + '</body></html>')
    return out.getvalue()


class Fixture:
    def __init__(self, root, private):
        self.payload = epub()
        # The catalog carries the reader's sampled digest, not a whole-file MD5.
        digest = hashlib.md5()
        for i in range(12):
            offset = 0 if i == 0 else 1024 << (2 * (i - 1))
            if offset >= len(self.payload): break
            digest.update(self.payload[offset:offset + 1024])
        self.document = digest.hexdigest()
        self.writes = []
        self.errors = []
        self.paired = False
        self.pair_calls = 0
        self.downloads = 0
        self.stop = threading.Event()
        self.domain = 'fixture.invalid'
        self.credentials = dict(server='https://' + self.domain, username='fixture-user', password='fixture-password', kind='sync')
        self.cert = root / 'cert.pem'
        key = root / 'key.pem'
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', str(key), '-out', str(self.cert), '-days', '1', '-subj', '/CN=' + self.domain, '-addext', 'subjectAltName=DNS:' + self.domain], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.context.load_cert_chain(self.cert, key)
        self.listener = socket.socket()
        self.loopback = socket.inet_ntoa(struct.pack('!I', socket.INADDR_LOOPBACK))
        self.listener.bind((self.loopback, 0))
        self.listener.listen(4)
        self.listener.settimeout(.1)
        self.port = self.listener.getsockname()[1]
        tail = private / 'tailscale'
        tail.mkdir(mode=0o700)
        self.local = socket.socket(socket.AF_UNIX)
        self.local.bind(str(tail / 'tailscaled.sock'))
        (tail / 'tailscaled.sock').chmod(0o600)
        self.local.listen(4)
        self.local.settimeout(.1)
        self.threads = [threading.Thread(target=self.serve, args=(self.listener, False)), threading.Thread(target=self.serve, args=(self.local, True))]
        for t in self.threads: t.start()

    @staticmethod
    def exact(s, size):
        out = b''
        while len(out) < size:
            part = s.recv(size - len(out))
            if not part: raise EOFError()
            out += part
        return out

    def request(self, s):
        header = b''
        while not header.endswith(b'\r\n\r\n'):
            if len(header) > 8192: raise ValueError('header budget')
            header += self.exact(s, 1)
        method, path = header.split(b' ')[:2]
        length = next((int(line.split(b':', 1)[1]) for line in header.split(b'\r\n') if line.lower().startswith(b'content-length:')), 0)
        if length > 8192: raise ValueError('request budget')
        return method, path, self.exact(s, length), header

    def serve(self, listener, local):
        while not self.stop.is_set():
            try: c, _ = listener.accept()
            except TimeoutError: continue
            try:
                with c:
                    c.settimeout(3)
                    if not local:
                        assert self.exact(c, 3) == bytes([5, 1, 0])
                        c.sendall(bytes([5, 0]))
                        h = self.exact(c, 5)
                        assert h[:4] == bytes([5, 1, 0, 3])
                        assert self.exact(c, h[4]).decode() == self.domain
                        self.exact(c, 2)
                        c.sendall(bytes([5, 0, 0, 1, 0, 0, 0, 0, 0, 0]))
                        c = self.context.wrap_socket(c, server_side=True)
                    with c:
                        method, path, raw, headers = self.request(c)
                        body = self.reply(method, path, raw, headers, local)
                        c.sendall(b'HTTP/1.0 200 OK\r\nConnection: close\r\nContent-Length: ' + str(len(body)).encode() + b'\r\n\r\n' + body)
            except Exception as e:
                self.errors.append(type(e).__name__)

    def reply(self, method, path, raw, headers, local):
        if local:
            if path == b'/localapi/v0/login-interactive':
                self.paired = True
                self.pair_calls += 1
            return json.dumps(dict(BackendState='Running' if self.paired else 'NeedsLogin')).encode()
        assert self.paired
        assert b'x-auth-user: fixture-user\r\n' in headers
        assert b'x-auth-key: ' + hashlib.md5(self.credentials['password'].encode()).hexdigest().encode() + b'\r\n' in headers
        if path == b'/api/v1/koreader/users/auth': return b'{}'
        if path.startswith(b'/api/v1/koreader/plugin/catalog/manifest?'):
            return json.dumps(dict(items=[dict(id=7, title='Fixture journey', authors=['Fixture author'], formats=['epub'], files=[dict(id=9, format='epub', sizeBytes=len(self.payload), contentVersion='fixture-revision', fileHash=self.document, downloadUrl='/api/v1/koreader/plugin/catalog/files/9/download')])], hasNext=False, nextCursor=None, restartRequired=False)).encode()
        if path == b'/api/v1/koreader/plugin/catalog/files/9/download':
            self.downloads += 1
            return self.payload
        if path == b'/api/v1/koreader/syncs/progress' and method == b'PUT':
            update = json.loads(raw)
            assert 0 < update['percentage'] < 1 and update['progress']
            self.writes.append(update)
            return json.dumps(dict(timestamp=update['timestamp'])).encode()
        if path.startswith(b'/api/v1/koreader/syncs/progress/'):
            return json.dumps(self.writes[-1] if self.writes else dict(percentage=0, progress='', timestamp=0)).encode()
        raise ValueError('unexpected fixture route')

    def close(self):
        self.stop.set()
        for t in self.threads: t.join(4)
        self.listener.close()
        self.local.close()
        assert all(not t.is_alive() for t in self.threads)
