import base64, json, os, socket, struct, urllib.request


class _WS:
    """Tiny RFC 6455 client (text frames only) so the helper needs no third-party package."""
    def __init__(self, url):
        assert url.startswith("ws://127.0.0.1:") or url.startswith("ws://localhost:"), "only loopback allowed"
        host_port, _, path = url[5:].partition("/")
        host, port = host_port.split(":")
        self.s = socket.create_connection((host, int(port)), timeout=30)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(("GET /%s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % (path, host_port, key)).encode())
        buf = b""
        while b"\r\n\r\n" not in buf:
            c = self.s.recv(4096)
            if not c: raise ConnectionError("handshake failed")
            buf += c
        if b" 101 " not in buf.split(b"\r\n")[0]: raise ConnectionError(buf.split(b"\r\n")[0].decode())
        self.rest = buf.split(b"\r\n\r\n", 1)[1]

    def _read(self, n):
        while len(self.rest) < n:
            c = self.s.recv(65536)
            if not c: raise ConnectionError("closed")
            self.rest += c
        d, self.rest = self.rest[:n], self.rest[n:]
        return d

    def send(self, text):
        p = text.encode(); h = bytearray([0x81]); n = len(p)
        h += bytes([0x80 | n]) if n < 126 else bytes([0x80 | 126]) + struct.pack(">H", n) if n < 65536 else bytes([0x80 | 127]) + struct.pack(">Q", n)
        m = os.urandom(4); self.s.sendall(bytes(h) + m + bytes(b ^ m[i % 4] for i, b in enumerate(p)))

    def recv(self):
        out = b""
        while True:
            b1, b2 = self._read(2); op = b1 & 15; n = b2 & 127
            if n == 126: n = struct.unpack(">H", self._read(2))[0]
            elif n == 127: n = struct.unpack(">Q", self._read(8))[0]
            d = self._read(n)
            if op == 8: raise ConnectionError("closed by browser")
            if op in (1, 0): out += d
            if b1 & 0x80 and op in (1, 0): return out.decode()


class Browser:
    """b = Browser(); b.goto(url); b.title(); b.text(); b.eval('document.title'); b.click('a'); b.screenshot('x.png')"""
    def __init__(self, port=None, tab=0):
        self.port = int(port or os.environ.get("SPS_CDP_PORT", "0"))
        if not self.port: raise RuntimeError("SPS_CDP_PORT not set: turn on the Python helper in SPS Browser settings")
        targets = [t for t in json.load(urllib.request.urlopen("http://127.0.0.1:%d/json" % self.port, timeout=10)) if t.get("type") == "page" and not t.get("url", "").startswith("file:")]
        if not targets: raise RuntimeError("no open web tab")
        self.ws = _WS(targets[tab]["webSocketDebuggerUrl"]); self._id = 0

    def cmd(self, method, **params):
        self._id += 1; self.ws.send(json.dumps({"id": self._id, "method": method, "params": params}))
        while True:
            m = json.loads(self.ws.recv())
            if m.get("id") == self._id:
                if "error" in m: raise RuntimeError(m["error"].get("message"))
                return m.get("result", {})

    def goto(self, url):
        if not url.startswith(("http://", "https://")): raise ValueError("http(s) only")
        self.cmd("Page.enable"); self.cmd("Page.navigate", url=url)
        for _ in range(300):
            if self.eval("document.readyState") == "complete": break
            import time; time.sleep(0.1)

    def eval(self, js):
        r = self.cmd("Runtime.evaluate", expression=js, returnByValue=True, awaitPromise=True)
        if "exceptionDetails" in r: raise RuntimeError(r["exceptionDetails"].get("text", "script error"))
        return r["result"].get("value")

    def title(self): return self.eval("document.title")
    def url(self): return self.eval("location.href")
    def text(self): return self.eval("document.body.innerText")
    def click(self, selector): return self.eval("(function(){var e=document.querySelector(%s);if(!e)return false;e.click();return true})()" % json.dumps(selector))
    def type(self, selector, value): return self.eval("(function(){var e=document.querySelector(%s);if(!e)return false;e.focus();e.value=%s;e.dispatchEvent(new Event('input',{bubbles:true}));return true})()" % (json.dumps(selector), json.dumps(value)))
    def screenshot(self, path):
        open(path, "wb").write(base64.b64decode(self.cmd("Page.captureScreenshot", format="png")["data"])); return path
