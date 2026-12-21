# Part of the Krolmeister Project (2019-2026).
"""A browser's remote debugging protocol over a websocket, written with the standard library alone: the handshake,
frames both ways (the client's masked, as the websocket standard asks), and a reader thread that sorts answers from
events."""
import base64
import json
import os
import queue
import socket
import struct
import threading
import urllib.parse


class CdpError(Exception):
    pass


class Connection:
    def __init__(self, ws_url, timeout=30):
        u = urllib.parse.urlparse(ws_url)
        self.sock = socket.create_connection((u.hostname, u.port or 80), timeout=timeout)
        key = base64.b64encode(os.urandom(16)).decode()
        path = u.path + ("?" + u.query if u.query else "")
        self.sock.sendall(("GET %s HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % (path, u.hostname, u.port, key)).encode())
        head = b""
        while b"\r\n\r\n" not in head:
            part = self.sock.recv(4096)
            if not part:
                raise CdpError("the browser closed the connection during the handshake")
            head += part
        head, _, self.buffer = head.partition(b"\r\n\r\n")
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise CdpError("handshake refused: %s" % head.split(b"\r\n")[0].decode(errors="replace"))
        self.sock.settimeout(None)
        self.next_id = 0
        self.answers = {}
        self.answered = threading.Condition()
        self.events = queue.Queue()
        self.listeners = []
        self.closed = False
        self.send_lock = threading.Lock()
        threading.Thread(target=self._read_all, daemon=True).start()

    # ── frames ──
    def _recv_exact(self, n):
        while len(self.buffer) < n:
            part = self.sock.recv(1 << 20)
            if not part:
                raise EOFError
            self.buffer += part
        data, self.buffer = self.buffer[:n], self.buffer[n:]
        return data

    def _read_frame(self):
        b0, b1 = self._recv_exact(2)
        fin, opcode, length = b0 & 0x80, b0 & 0x0F, b1 & 0x7F
        if length == 126:
            length = struct.unpack(">H", self._recv_exact(2))[0]
        elif length == 127:
            length = struct.unpack(">Q", self._recv_exact(8))[0]
        mask = self._recv_exact(4) if b1 & 0x80 else None
        data = self._recv_exact(length)
        if mask:
            data = bytes(c ^ mask[i % 4] for i, c in enumerate(data))
        return fin, opcode, data

    def _send_frame(self, opcode, data):
        head = bytes([0x80 | opcode])
        n = len(data)
        if n < 126:
            head += bytes([0x80 | n])
        elif n < 65536:
            head += bytes([0x80 | 126]) + struct.pack(">H", n)
        else:
            head += bytes([0x80 | 127]) + struct.pack(">Q", n)
        mask = os.urandom(4)
        masked = bytes(c ^ mask[i % 4] for i, c in enumerate(data))
        with self.send_lock:
            self.sock.sendall(head + mask + masked)

    def _read_all(self):
        pieces = []
        try:
            while True:
                fin, opcode, data = self._read_frame()
                if opcode == 8:
                    break
                if opcode == 9:
                    self._send_frame(10, data)
                    continue
                if opcode in (0, 1, 2):
                    pieces.append(data)
                    if not fin:
                        continue
                    message = json.loads(b"".join(pieces).decode("utf-8"))
                    pieces = []
                    if "id" in message:
                        with self.answered:
                            self.answers[message["id"]] = message
                            self.answered.notify_all()
                    else:
                        for listener in self.listeners:
                            listener(message)
                        self.events.put(message)
        except (EOFError, OSError, ValueError):
            pass
        self.closed = True
        with self.answered:
            self.answered.notify_all()

    # ── commands ──
    def send(self, method, params=None, timeout=60, session=None):
        self.next_id += 1
        mid = self.next_id
        message = {"id": mid, "method": method, "params": params or {}}
        if session:
            message["sessionId"] = session
        self._send_frame(1, json.dumps(message).encode("utf-8"))
        with self.answered:
            if not self.answered.wait_for(lambda: mid in self.answers or self.closed, timeout):
                raise CdpError("%s: no answer in %d s" % (method, timeout))
            if mid not in self.answers:
                raise CdpError("%s: the browser closed the connection" % method)
            answer = self.answers.pop(mid)
        if "error" in answer:
            raise CdpError("%s: %s" % (method, answer["error"].get("message")))
        return answer.get("result", {})

    def evaluate(self, expression, timeout=60):
        r = self.send("Runtime.evaluate", {"expression": expression, "returnByValue": True, "awaitPromise": True}, timeout)
        if "exceptionDetails" in r:
            raise CdpError("script error: %s" % r["exceptionDetails"].get("text"))
        return r.get("result", {}).get("value")

    def close(self):
        try:
            self._send_frame(8, b"")
        except OSError:
            pass
        try:
            self.sock.close()
        except OSError:
            pass
