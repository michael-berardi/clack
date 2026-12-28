#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CLACK="${1:-$ROOT/build/clack}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

python3 - "$CLACK" "$TMP" << 'PY'
import http.server, socketserver, threading, subprocess, sys, time

clack, tmp = sys.argv[1], sys.argv[2]

class SSEHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args): pass
    def do_POST(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        if self.path == "/active":
            for i in range(6):
                time.sleep(0.35)
                self.wfile.write(f"data: chunk{i}\n\n".encode())
                self.wfile.flush()
            self.wfile.write(b"data: [DONE]\n\n")
            self.wfile.flush()
        elif self.path == "/stall":
            self.wfile.write(b"data: first\n\n")
            self.wfile.flush()
            time.sleep(3.5)

class Server(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True

srv = Server(("127.0.0.1", 0), SSEHandler)
port = srv.server_address[1]
threading.Thread(target=srv.serve_forever, daemon=True).start()

prog = f'''
fn main() {{
    let s1 = std::http::sse_open("POST", "http://127.0.0.1:{port}/active", "{{}}", "", 900);
    let mut n = 0;
    while true {{
        match std::http::sse_next(s1) {{
            Some(_) => {{ n = n + 1; }}
            None => {{ break; }}
        }}
    }}
    let st1 = std::http::sse_status(s1);
    let err1 = std::http::sse_error(s1);
    std::http::sse_close(s1);
    assert_eq!(n, 7);
    assert_eq!(st1, 200);
    assert_eq!(err1, "");

    let t0 = std::time::monotonic_ns();
    let s2 = std::http::sse_open("POST", "http://127.0.0.1:{port}/stall", "{{}}", "", 900);
    let mut n2 = 0;
    while true {{
        match std::http::sse_next(s2) {{
            Some(_) => {{ n2 = n2 + 1; }}
            None => {{ break; }}
        }}
    }}
    let elapsed_ms = (std::time::monotonic_ns() - t0) / 1000000;
    let err2 = std::http::sse_error(s2);
    std::http::sse_close(s2);
    assert_eq!(n2, 1);
    assert!(elapsed_ms >= 800 && elapsed_ms < 2800, "unexpected elapsed_ms={{}}", elapsed_ms);
    assert!(err2.contains("Timeout") || err2.contains("timed out"), "unexpected err2={{}}", err2);
    let s3 = std::http::sse_open("POST", "http://127.0.0.1:{port}/active", "{{}}", "", 9223372036854775807);
    let mut n3 = 0;
    while true {{
        match std::http::sse_next(s3) {{
            Some(_) => {{ n3 = n3 + 1; }}
            None => {{ break; }}
        }}
    }}
    let st3 = std::http::sse_status(s3);
    let err3 = std::http::sse_error(s3);
    std::http::sse_close(s3);
    assert_eq!(n3, 7);
    assert_eq!(st3, 200);
    assert_eq!(err3, "");

    println!("sse_idle_ok elapsed_ms={{}}", elapsed_ms);
}}
'''
src = f"{tmp}/sse_idle.cl"
open(src, "w").write(prog)
p = subprocess.run([clack, "run", src], capture_output=True, text=True)
srv.shutdown()
if p.returncode != 0 or "sse_idle_ok" not in p.stdout:
    print("FAIL", p.returncode, p.stdout, p.stderr)
    sys.exit(1)
print("ok   " + p.stdout.strip())
PY
