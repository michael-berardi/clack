"""A local HTTP and HTTPS server for test_http_send.sh. Prints "PORT TLSPORT" and serves until it is stopped."""
import http.server, json, os, ssl, sys, threading, time


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, status, body=b"", headers=()):
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?")[0]
        size = int(self.headers.get("Content-Length") or 0)
        sent = self.rfile.read(size).decode()
        if path == "/echo":
            seen = {k.lower(): v for k, v in self.headers.items()}
            body = json.dumps({"method": self.command, "path": self.path, "body": sent,
                               "auth": seen.get("authorization", ""), "agent": seen.get("user-agent", ""),
                               "type": seen.get("content-type", ""), "extra": seen.get("x-extra", ""),
                               "cookie": seen.get("cookie", ""), "length": seen.get("content-length", "")}).encode()
            self.reply(200, body, [("Content-Type", "application/json"), ("X-Reply", "yes"), ("Set-Cookie", "a=1"), ("Set-Cookie", "b=2")])
        elif path == "/rate-limit":
            self.reply(429, headers=[("X-Label", "caf\xe9"), ("Retry-After", "90")])
        elif path == "/missing":
            self.reply(404, b"nothing here")
        elif path == "/slow":
            time.sleep(600)
            self.reply(200, b"late")
        elif path == "/hop":
            self.reply(302, headers=[("Location", "/echo")])
        elif path == "/see":
            self.reply(303, headers=[("Location", "/echo")])
        elif path == "/away":  # the same server under another host name
            self.reply(302, headers=[("Location", "http://localhost:%d/echo" % self.server.server_port)])
        elif path == "/file":
            self.reply(302, headers=[("Location", "file:///etc/hosts")])
        elif path == "/loop":
            self.reply(302, headers=[("Location", "/loop")])
        elif path == "/big":
            self.reply(200, b"x" * 100000)
        elif path == "/empty":
            self.reply(200)
        elif path == "/events":  # two at once, one later, and then nothing for long
            self.send_response(200); self.send_header("Content-Type", "text/event-stream"); self.end_headers()
            self.wfile.write(b"event: a\ndata: 1\n\ndata: 2\r\ndata: 3\r\n\r\n"); self.wfile.flush()
            time.sleep(0.5)
            self.wfile.write("data: \u00fc\n\n".encode()); self.wfile.flush()
            time.sleep(600)
        elif path == "/short":  # less than it said
            self.send_response(200); self.send_header("Content-Length", "10"); self.end_headers()
            self.wfile.write(b"12345"); self.close_connection = True
        else:
            self.reply(400)

    do_POST = do_PUT = do_PATCH = do_DELETE = do_HEAD = do_GET


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, address):
        pass  # clients that stop early, and refused certificates


plain = Server(("127.0.0.1", 0), Handler)
tls = Server(("127.0.0.1", 0), Handler)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(sys.argv[1], sys.argv[2])
tls.socket = context.wrap_socket(tls.socket, server_side=True, do_handshake_on_connect=False)
threading.Thread(target=tls.serve_forever, daemon=True).start()
print(plain.server_port, tls.server_port, flush=True)
# Never outlive the test: stop when the shell that started this is gone.
parent = os.getppid()
def watch():
    while os.getppid() == parent:
        time.sleep(0.5)
    os._exit(0)
threading.Thread(target=watch, daemon=True).start()
plain.serve_forever()
