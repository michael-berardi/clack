"""A small client of a language server: it talks JSON-RPC over the pipes of a child. Only the standard library."""
import json, os, pathlib, queue, subprocess, sys, threading, time

sys.setrecursionlimit(1 << 20)  # an answer about 20,000 nested calls is as deep, and Python before 3.12 counts that
threading.stack_size(256 << 20)


class Gone(Exception):
    pass


class Server:
    def __init__(self, clack, root=None, env=None, encodings=None, start=True):
        self.process = subprocess.Popen([clack, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=env)
        self.incoming, self.replies, self.requests, self.logs = queue.Queue(), {}, [], []
        self.said, self.texts, self.last = {}, {}, 0   # diagnostics by file; [version, text] by file
        threading.Thread(target=self._read, daemon=True).start()
        if not start:
            return
        can = {"textDocument": {"completion": {"completionItem": {"snippetSupport": True}}, "documentSymbol": {"hierarchicalDocumentSymbolSupport": True}},
               "workspace": {"didChangeWatchedFiles": {"dynamicRegistration": True}}, "general": {"positionEncodings": encodings or ["utf-16"]}}
        self.can = self.ask("initialize", {"processId": os.getpid(), "rootUri": root and uri(root), "capabilities": can})
        self.tell("initialized", {})

    def _read(self):
        f = self.process.stdout
        while True:
            length = None
            while line := f.readline():
                if not line.strip():
                    break
                name, value = line.split(b":", 1)
                if name.lower() == b"content-length":
                    length = int(value)
            if length is None:
                self.incoming.put(None)
                return
            self.incoming.put(json.loads(f.read(length)))

    def raw(self, body):
        self.process.stdin.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
        self.process.stdin.flush()

    def tell(self, method, params):
        self.raw(json.dumps({"jsonrpc": "2.0", "method": method, "params": params}).encode())

    def send(self, method, params):
        self.last += 1
        self.raw(json.dumps({"jsonrpc": "2.0", "id": self.last, "method": method, "params": params}).encode())
        return self.last

    def pump(self, seconds):
        try:
            m = self.incoming.get(timeout=max(seconds, 0.001))
        except queue.Empty:
            raise TimeoutError("no answer in time") from None
        if m is None:
            raise Gone(f"the server ended with {self.process.wait()}")
        if "method" not in m:
            self.replies[m["id"]] = m
        elif "id" in m:
            self.requests.append(m)
            self.raw(json.dumps({"jsonrpc": "2.0", "id": m["id"], "result": None}).encode())
        elif m["method"] == "textDocument/publishDiagnostics":
            self.said[m["params"]["uri"]] = m["params"]
        else:
            self.logs.append(m)

    def reply(self, number, seconds=60):
        end = time.time() + seconds
        while number not in self.replies:
            self.pump(end - time.time())
        return self.replies.pop(number)

    def ask(self, method, params, seconds=60):
        m = self.reply(self.send(method, params), seconds)
        return m if "error" in m else m["result"]

    def open(self, path, text=None):
        if text is None:
            text = pathlib.Path(path).read_text()
        self.texts[uri(path)] = [1, text]
        self.tell("textDocument/didOpen", {"textDocument": {"uri": uri(path), "languageId": "clack", "version": 1, "text": text}})
        return uri(path)

    def replace(self, u, text):
        """The whole text anew."""
        self.texts[u] = [self.texts[u][0] + 1, text]
        self.tell("textDocument/didChange", {"textDocument": {"uri": u, "version": self.texts[u][0]}, "contentChanges": [{"text": text}]})

    def edit(self, u, start, end, new):
        version, text = self.texts[u]
        self.texts[u] = [version + 1, text[:start] + new + text[end:]]
        self.tell("textDocument/didChange", {"textDocument": {"uri": u, "version": version + 1}, "contentChanges": [{"range": {"start": position(text, start), "end": position(text, end)}, "text": new}]})

    def close(self, u):
        self.tell("textDocument/didClose", {"textDocument": {"uri": u}})
        del self.texts[u]

    def checked(self, u, seconds=120):
        """What is wrong with the text as it is now."""
        end = time.time() + seconds
        while self.said.get(u, {}).get("version") != self.texts[u][0]:
            self.pump(end - time.time())
        return self.said[u]["diagnostics"]

    def until(self, what, seconds=60):
        """Goes on listening until `what()` holds."""
        end = time.time() + seconds
        while not (r := what()):
            if time.time() > end:
                return r
            try:
                self.pump(0.05)
            except TimeoutError:
                pass
        return r

    def at(self, method, u, offset, **more):
        return self.ask("textDocument/" + method, {"textDocument": {"uri": u}, "position": position(self.texts[u][1], offset), **more})

    def of(self, method, u, **more):
        return self.ask("textDocument/" + method, {"textDocument": {"uri": u}, **more})

    def stop(self):
        self.ask("shutdown", None)
        self.tell("exit", None)
        return self.process.wait(20)


def uri(path):
    return pathlib.Path(path).absolute().as_uri()


def position(text, offset):
    """A character outside the 16-bit plane counts as two."""
    start = text.rfind("\n", 0, offset) + 1
    return {"line": text.count("\n", 0, offset), "character": len(text[start:offset].encode("utf-16-le")) // 2}


def offset(text, p):
    at = 0
    for _ in range(p["line"]):
        at = text.index("\n", at) + 1
    units = p["character"]
    while units > 0:
        units -= len(text[at].encode("utf-16-le")) // 2
        at += 1
    return at


def spanned(text, r):
    return text[offset(text, r["start"]):offset(text, r["end"])]


def applied(text, edits):
    for e in sorted(edits, key=lambda e: offset(text, e["range"]["start"]), reverse=True):
        text = text[:offset(text, e["range"]["start"])] + e["newText"] + text[offset(text, e["range"]["end"]):]
    return text
