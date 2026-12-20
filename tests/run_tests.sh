#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CLACK="$ROOT/build/clack"
TMP="$ROOT/tests/tmp/suite"
rm -rf "$TMP"
mkdir -p "$TMP"

PASS=0
FAIL=0

pass() { PASS=$((PASS + 1)); printf "  [PASS] %s\n" "$1"; }
fail() { FAIL=$((FAIL + 1)); printf "  [FAIL] %s\n" "$1"; }

expect_diag() {
  local label="$1"; local code="$2"; shift 2
  local out rc=0
  out="$("$@" 2>&1)" || rc=$?
  if [ "$rc" -ne 0 ] && printf "%s" "$out" | grep -q "\"$code\""; then
    pass "$label"
  else
    echo "    expected rc!=0 and code $code, got rc=$rc out=$out"
    fail "$label"
  fi
}


echo "=== Clack End-to-End Test Suite ==="

# 1. Examples
if "$CLACK" run "$ROOT/examples/hello" | grep -q "Hello from Clack!"; then pass "example/hello"; else fail "example/hello"; fi
if "$CLACK" test "$ROOT/examples/contracts" >/dev/null; then pass "example/contracts tests"; else fail "example/contracts tests"; fi
if "$CLACK" test "$ROOT/examples/json_sha256" >/dev/null; then pass "example/json_sha256 tests"; else fail "example/json_sha256 tests"; fi
if "$CLACK" test "$ROOT/examples/bank" >/dev/null; then pass "example/bank tests"; else fail "example/bank tests"; fi

# 2. Strict contract verification (proved case)
cat << 'CL' > "$TMP/proved_math.cl"
#[total]
pub fn max_i64(a: i64, b: i64) -> i64
    ensures { result >= a && result >= b }
{
    if a >= b { a } else { b }
}

#[total]
pub fn clamp(x: i64, lo: i64, hi: i64) -> i64
    requires { lo <= hi }
    ensures { result >= lo && result <= hi }
{
    if x < lo { lo } else if x > hi { hi } else { x }
}

#[total]
pub fn safe_div(a: i64, b: i64) -> i64
    requires { a >= 0 && a <= 1000000 && b > 0 && b <= 1000000 }
    ensures { result >= 0 }
{
    a / b
}

fn main() {
    assert_eq!(max_i64(3, 9), 9);
    assert_eq!(clamp(150, 0, 100), 100);
    assert_eq!(safe_div(84, 2), 42);
}
CL

if "$CLACK" verify --strict --emit-evidence "$TMP/proved.evidence.json" --emit-antt "$TMP/antt_out" "$TMP/proved_math.cl" >/dev/null \
   && grep -q '"assurance_level":"contract-verified"' "$TMP/proved.evidence.json" \
   && grep -q '"unproved":0' "$TMP/proved.evidence.json" \
   && [ -d "$TMP/antt_out" ]; then
  pass "contracts/strict-verify + evidence + antt-export"
else
  fail "contracts/strict-verify + evidence + antt-export"
fi

# 3. Soundness: unknown MUST NEVER become proved
cat << 'CL' > "$TMP/unproved.cl"
fn mystery(x: i64) -> i64
    ensures { result == 777 }
{
    x + 1
}
fn main() { let _ = mystery(1); }
CL
expect_diag "trust/unknown-never-proved (CL5010)" CL5010 "$CLACK" verify --strict --json "$TMP/unproved.cl"

# 4. Rattle-hole trust regressions
cat << 'CL' > "$TMP/shadow.cl"
const LIMIT: i64 = 100;
fn f(x: i64) -> bool { match x { LIMIT => true, _ => false } }
fn main() { let _ = f(1); }
CL
expect_diag "trust/rattle-hole-pattern-shadow-const (CL5001 + fix)" CL5001 "$CLACK" check --json "$TMP/shadow.cl"

cat << 'CL' > "$TMP/new_req.cl"
fn bad(x: &mut i64) -> i64 requires { x.new > 0 } { 0 }
fn main() {}
CL
expect_diag "trust/rattle-hole-new-in-requires (CL5002)" CL5002 "$CLACK" check --json "$TMP/new_req.cl"

cat << 'CL' > "$TMP/ext_axiom.cl"
extern "C" { fn puts(s: i64) -> i32; }
fn main() {}
CL
expect_diag "trust/rattle-hole-extern-axiom (CL5003)" CL5003 "$CLACK" check --json "$TMP/ext_axiom.cl"

# 5. Linearity & Ownership & Effects
cat << 'CL' > "$TMP/linear_leak.cl"
#[linear]
struct Handle { id: i64 }
fn leak() { let h = Handle { id: 1 }; }
fn main() { leak(); }
CL
expect_diag "ownership/linear-unconsumed (CL4001)" CL4001 "$CLACK" check --json "$TMP/linear_leak.cl"

cat << 'CL' > "$TMP/use_after_move.cl"
struct Boxed { name: String }
fn drop_it(b: Boxed) { println!("{}", b.name); }
fn main() {
    let b = Boxed { name: "x" };
    drop_it(b);
    drop_it(b);
}
CL
expect_diag "ownership/use-after-move (CL4003)" CL4003 "$CLACK" check --json "$TMP/use_after_move.cl"

cat << 'CL' > "$TMP/total_io.cl"
#[total]
fn f(x: i64) -> i64 { println!("{}", x); x }
fn main() { let _ = f(1); }
CL
expect_diag "effects/total-forbids-io (CL3102)" CL3102 "$CLACK" check --json "$TMP/total_io.cl"

# 6. Stale-cache & evidence integrity (fixes Rattle's stale cache hole)
cat << 'CL' > "$TMP/cache_a.cl"
fn main() { println!("version-1"); }
CL
"$CLACK" build -o "$TMP/cache_bin" --emit-evidence "$TMP/ev1.json" "$TMP/cache_a.cl"
out1="$("$TMP/cache_bin")"
hash1="$(shasum -a 256 "$TMP/cache_bin" | awk '{print $1}')"
cat << 'CL' > "$TMP/cache_a.cl"
fn main() { println!("version-2"); }
CL
"$CLACK" build -o "$TMP/cache_bin" --emit-evidence "$TMP/ev2.json" "$TMP/cache_a.cl"
out2="$("$TMP/cache_bin")"
hash2="$(shasum -a 256 "$TMP/cache_bin" | awk '{print $1}')"
if [ "$out1" = "version-1" ] && [ "$out2" = "version-2" ] && [ "$hash1" != "$hash2" ] \
   && grep -q "\"binary_sha256\":\"$hash2\"" "$TMP/ev2.json"; then
  pass "trust/stale-cache-invalidation + binary-sha256-evidence-binding"
else
  fail "trust/stale-cache-invalidation + binary-sha256-evidence-binding"
fi

# 7. Comprehensive stdlib vectors (NIST SHA-256, RFC 8259/8785 JSON, Base64, Hex, FS, Process, Regex, Unicode NFC, Math)
cat << 'CL' > "$TMP/stdlib_vectors.cl"
#[test]
fn test_sha256_nist_vectors() {
    assert_eq!(std::crypto::sha256::str(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert_eq!(std::crypto::sha256::str("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert_eq!(
        std::crypto::sha256::str("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
    );
}

#[test]
fn test_json_rfc8259_and_canonical() {
    let v = std::json::parse("{\"z\":1,\"a\":{\"d\":true,\"b\":[3,2,1]}}").unwrap();
    assert_eq!(std::json::stringify_canonical(v), "{\"a\":{\"b\":[3,2,1],\"d\":true},\"z\":1}");
    assert!(std::json::parse("{bad json").is_err());
}

#[test]
fn test_encoding_and_regex() {
    assert_eq!(std::encoding::base64::encode("Clack!"), "Q2xhY2sh");
    assert_eq!(std::encoding::hex::encode("AZ"), "415a");
    assert!(std::regex::is_match("^[a-z]+-[0-9]+$", "clack-2026"));
    assert!(!std::regex::is_match("^[a-z]+-[0-9]+$", "CLACK"));
}

#[test]
fn test_fs_and_process() {
    let p = "/tmp/clack_test_atomic_io.txt";
    assert!(std::fs::write_atomic(p, "atomic-ok").is_ok());
    assert!(std::fs::exists(p));
    assert_eq!(std::fs::read_to_string(p).unwrap(), "atomic-ok");
    assert!(std::fs::remove_file(p).is_ok());
    let out = std::process::run("echo", vec!["proc-ok"], ".");
    assert!(out.ok);
    assert_eq!(out.stdout_str.trim(), "proc-ok");
}

fn main() {}
CL
if "$CLACK" test "$TMP/stdlib_vectors.cl" >/dev/null; then
  pass "stdlib/nist-sha256 + rfc8259-json + base64 + hex + regex + fs + process"
else
  fail "stdlib/nist-sha256 + rfc8259-json + base64 + hex + regex + fs + process"
fi

# 8. Runtime safety: checked overflow & out-of-bounds panic cleanly (zero UB)
cat << 'CL' > "$TMP/overflow_trap.cl"
fn main() {
    let a: i64 = 9223372036854775807;
    let b: i64 = 1;
    println!("{}", a + b);
}
CL
if ! "$CLACK" run "$TMP/overflow_trap.cl" >/dev/null 2>&1; then
  pass "safety/checked-i64-overflow-traps-cleanly"
else
  fail "safety/checked-i64-overflow-traps-cleanly"
fi

cat << 'CL' > "$TMP/oob_trap.cl"
fn main() {
    let v: Vec<i64> = vec![1, 2, 3];
    println!("{}", v[99]);
}
CL
if ! "$CLACK" run "$TMP/oob_trap.cl" >/dev/null 2>&1; then
  pass "safety/bounds-check-traps-cleanly"
else
  fail "safety/bounds-check-traps-cleanly"
fi

# 9. C-FFI staticlib + generated header
"$CLACK" build --crate-type staticlib --emit-header "$TMP/ffi_c.h" -o "$TMP/libffi_c.a" "$ROOT/examples/ffi_c" >/dev/null
cat << 'C' > "$TMP/ffi_caller.c"
#include <assert.h>
#include "ffi_c.h"
int main(void) {
    assert(clack_add_i64_export(19, 23) == 42);
    Vec2 a = {3.0, 4.0}, b = {2.0, 5.0};
    double d = clack_vec2_dot(a, b);
    assert(d > 25.99 && d < 26.01);
    return 0;
}
C
if cc -O2 -I"$TMP" "$TMP/ffi_caller.c" "$TMP/libffi_c.a" -lm -o "$TMP/ffi_caller" && "$TMP/ffi_caller"; then
  pass "ffi/staticlib + generated-header + native-C-caller"
else
  fail "ffi/staticlib + generated-header + native-C-caller"
fi

# 10. Multi-file module test
mkdir -p "$TMP/multimod/src"
cat << 'TOML' > "$TMP/multimod/clack.toml"
[package]
name = "multimod"
version = "0.1.0"
edition = "2026"
TOML
cat << 'CL' > "$TMP/multimod/src/math.cl"
pub fn square(x: i64) -> i64 {
    x * x
}
CL
cat << 'CL' > "$TMP/multimod/src/main.cl"
mod math;
fn main() {
    println!("sq={}", math::square(9));
}
CL
if "$CLACK" run "$TMP/multimod" | grep -q "sq=81"; then
  pass "modules/multi-file-mod"
else
  fail "modules/multi-file-mod"
fi

# 11. CLI commands (doctor, fmt, cache, migrate)
if "$CLACK" doctor --json | grep -q '"schema_version":"1.0.0"' \
   && "$CLACK" cache stats --json | grep -q '"entry_count"' \
   && "$CLACK" fmt "$TMP/proved_math.cl" >/dev/null; then
  pass "cli/doctor + cache + fmt"
else
  fail "cli/doctor + cache + fmt"
fi


# 12. Dedicated trust regression scripts (cited in docs/RATTLE_COMPARISON.md)
for ts in "$ROOT"/tests/trust/test_*.sh; do
  tname="$(basename "$ts")"
  if bash "$ts" >/dev/null 2>&1; then
    pass "trust-script/$tname"
  else
    fail "trust-script/$tname"
  fi
done


# 13. #[total] termination enforcement (CL3104: trivial invariant & mutual recursion)
cat << 'CL' > "$TMP/total_loop.cl"
#[total]
fn g() -> i64 { let mut i = 0; while true invariant { true } { i = 0; } i }
fn main() { let _ = g(); }
CL
expect_diag "effects/total-forbids-unbounded-while (CL3104)" CL3104 "$CLACK" check --json "$TMP/total_loop.cl"

cat << 'CL' > "$TMP/total_mutual.cl"
#[total]
fn a(n: i64) -> i64 { b(n) }
#[total]
fn b(n: i64) -> i64 { a(n) }
fn main() { let _ = a(1); }
CL
expect_diag "effects/total-forbids-mutual-recursion (CL3104)" CL3104 "$CLACK" check --json "$TMP/total_mutual.cl"

# 14. DWARF debug info check (macOS dSYM / dwarfdump when available)
if command -v dwarfdump >/dev/null 2>&1; then
  "$CLACK" build --no-cache -o "$TMP/dbg_bin" "$ROOT/examples/hello" >/dev/null
  if [ -d "$TMP/dbg_bin.dSYM" ] && [ "$(dwarfdump "$TMP/dbg_bin.dSYM" 2>/dev/null | grep -c "DW_TAG")" -gt 0 ]; then
    pass "debug/dwarf-dsym-emitted"
  else
    fail "debug/dwarf-dsym-emitted"
  fi
fi


# 15. Clack v0.3.0 native stdlib: std::thread, std::sync, std::net, std::http + SSE, process batch/timeout, io extras
cat << 'CL' > "$TMP/v03_concurrency.cl"
fn worker(arg: i64) -> i64 {
    let ch = arg;
    std::sync::channel_send(ch, "from-worker");
    arg * 2
}

fn main() {
    let m = std::sync::mutex_new();
    std::sync::mutex_lock(m);
    std::sync::mutex_unlock(m);
    std::sync::mutex_drop(m);

    let ch = std::sync::channel_new();
    let t = std::thread::spawn(worker, ch);
    let r = std::thread::join(t);
    assert_eq!(r, ch * 2);
    let got = std::sync::channel_recv(ch);
    match got {
        Some(msg) => assert_eq!(msg, "from-worker"),
        None => panic!("expected message"),
    }
    std::sync::channel_close(ch);
    let after = std::sync::channel_try_recv(ch);
    match after {
        Some(_) => panic!("expected None after close"),
        None => {}
    }
    std::sync::channel_drop(ch);

    // Parallel batch execution (4x 0.12s sleeps should finish well under 0.4s)
    let t0 = std::time::monotonic_ns();
    let cmds = "[{\"cmd\":\"sleep 0.12 && echo a\"},{\"cmd\":\"sleep 0.12 && echo b\"},{\"cmd\":\"sleep 0.12 && echo c\"},{\"cmd\":\"sleep 0.12 && echo d\"}]";
    let res_json = std::process::run_batch(cmds, 4);
    let dt_ms = (std::time::monotonic_ns() - t0) / 1000000;
    let parsed = std::json::parse(res_json).unwrap();
    assert_eq!(parsed.len(), 4);
    assert!(dt_ms < 450);

    // Process timeout
    let args = vec!["-c", "sleep 2"];
    let to_out = std::process::run_timeout("/bin/sh", args, "", 120);
    assert!(!to_out.ok);

    // Extra IO
    std::io::eprint("");
    std::io::flush();
    let _tty = std::io::is_tty();
    println!("v03_concurrency=ok");
}
CL
if "$CLACK" run "$TMP/v03_concurrency.cl" | grep -q "v03_concurrency=ok"; then
  pass "v03/thread + sync + run_batch + run_timeout + io"
else
  fail "v03/thread + sync + run_batch + run_timeout + io"
fi

# 15b. std::net TCP & Unix socket roundtrip
cat << 'CL' > "$TMP/v03_net.cl"
fn tcp_echo_server(listener: i64) -> i64 {
    let client = std::net::tcp_accept(listener);
    if client < 0 { return -1; }
    let data = std::net::read(client, 1024);
    let _ = std::net::write(client, format!("echo:{}", data));
    std::net::close(client);
    std::net::close(listener);
    0
}

fn unix_echo_server(listener: i64) -> i64 {
    let client = std::net::tcp_accept(listener);
    if client < 0 { return -1; }
    let data = std::net::read(client, 1024);
    let _ = std::net::write(client, format!("unix:{}", data));
    std::net::close(client);
    std::net::close(listener);
    0
}

fn main() {
    let args = std::env::args();
    let port_str = args[1].clone();
    let sock_path = args[2].clone();
    let port = port_str.parse_i64().unwrap();

    let l = std::net::tcp_listen("127.0.0.1", port);
    assert!(l >= 0);
    let st = std::thread::spawn(tcp_echo_server, l);
    let c = std::net::tcp_connect("127.0.0.1", port, 3000);
    assert!(c >= 0);
    let _ = std::net::write(c, "hello-tcp");
    let reply = std::net::read(c, 1024);
    std::net::close(c);
    let _ = std::thread::join(st);
    assert_eq!(reply, "echo:hello-tcp");

    let ul = std::net::unix_listen(sock_path.clone());
    assert!(ul >= 0);
    let ut = std::thread::spawn(unix_echo_server, ul);
    let uc = std::net::unix_connect(sock_path);
    assert!(uc >= 0);
    let _ = std::net::write(uc, "hello-unix");
    let ureply = std::net::read(uc, 1024);
    std::net::close(uc);
    let _ = std::thread::join(ut);
    assert_eq!(ureply, "unix:hello-unix");
    println!("v03_net=ok");
}
CL
NET_PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); p=s.getsockname()[1]; s.close(); print(p)')
if "$CLACK" run "$TMP/v03_net.cl" -- "$NET_PORT" "$TMP/test.sock" | grep -q "v03_net=ok"; then
  pass "v03/net-tcp-and-unix-sockets"
else
  fail "v03/net-tcp-and-unix-sockets"
fi

# 15c. std::http GET / POST JSON / SSE streaming against live local server
cat << 'CL' > "$TMP/v03_http.cl"
fn main() {
    let args = std::env::args();
    let base = args[1].clone();

    let g = std::http::get(format!("{}/ping", base));
    assert!(g.ok);
    assert_eq!(g.status, 200);
    assert_eq!(g.body, "pong");

    let p = std::http::post_json(
        format!("{}/echo", base),
        "{\"X-Clack-Test\":\"v03\"}",
        "{\"msg\":\"hello\"}"
    );
    assert!(p.ok);
    assert_eq!(p.status, 200);
    let pj = std::json::parse(p.body).unwrap();
    assert_eq!(pj.get("msg").as_str(), "hello");
    assert_eq!(pj.get("hdr").as_str(), "v03");

    // SSE stream test
    let sse = std::http::sse_open(
        "POST",
        format!("{}/sse", base),
        "{\"Accept\":\"text/event-stream\"}",
        "{\"stream\":true}",
        10000
    );
    assert!(sse > 0);
    let mut events: i64 = 0;
    let mut combined = String::new();
    while true {
        match std::http::sse_next(sse) {
            Some(ev_json) => {
                let ev = std::json::parse(ev_json).unwrap();
                let data = ev.get("data").as_str();
                combined.push_str(data);
                events = events + 1;
            }
            None => { break; }
        }
    }
    assert_eq!(std::http::sse_status(sse), 200);
    assert_eq!(events, 3);
    assert_eq!(combined, "alpha|beta|gamma");
    std::http::sse_close(sse);

    // Non-2xx error status check
    let e429 = std::http::get(format!("{}/rate-limit", base));
    assert!(e429.ok);
    assert_eq!(e429.status, 429);
    println!("v03_http_sse=ok");
}
CL

python3 - "$TMP/http_port.txt" <<'PYSRV' >/dev/null 2>&1 &
import http.server, json, sys, time
port_file = sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == "/ping":
            self.send_response(200); self.send_header("Content-Type","text/plain"); self.end_headers()
            self.wfile.write(b"pong")
        elif self.path == "/rate-limit":
            self.send_response(429); self.send_header("Content-Type","application/json"); self.end_headers()
            self.wfile.write(b'{"error":"slow_down"}')
        else:
            self.send_response(404); self.end_headers()
    def do_POST(self):
        n = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(n).decode()
        if self.path == "/echo":
            obj = json.loads(body)
            out = json.dumps({"msg": obj["msg"], "hdr": self.headers.get("X-Clack-Test", "")}).encode()
            self.send_response(200); self.send_header("Content-Type","application/json"); self.end_headers()
            self.wfile.write(out)
        elif self.path == "/sse":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            for ev, d in [("delta", "alpha|"), ("delta", "beta|"), ("done", "gamma")]:
                self.wfile.write(f"event: {ev}\ndata: {d}\n\n".encode())
                self.wfile.flush()
                time.sleep(0.01)
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
open(port_file, "w").write(str(srv.server_address[1]))
srv.serve_forever()
PYSRV
HTTP_SRV_PID=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s "$TMP/http_port.txt" ] && break; sleep 0.05; done
HTTP_PORT=$(cat "$TMP/http_port.txt" 2>/dev/null || echo 0)
if "$CLACK" run "$TMP/v03_http.cl" -- "http://127.0.0.1:$HTTP_PORT" | grep -q "v03_http_sse=ok"; then
  pass "v03/http-get-post-sse-streaming"
else
  fail "v03/http-get-post-sse-streaming"
fi
kill "$HTTP_SRV_PID" 2>/dev/null || true; wait "$HTTP_SRV_PID" 2>/dev/null || true

# 15d. Effect safety: #[pure] forbids std::http::get / std::net::tcp_connect / std::thread::spawn
cat << 'CL' > "$TMP/pure_http.cl"
#[pure]
fn sneaky() -> i64 {
    let r = std::http::get("https://example.com");
    r.status
}
fn main() { let _ = sneaky(); }
CL
expect_diag "effects/pure-forbids-http (CL3102)" CL3102 "$CLACK" check --json "$TMP/pure_http.cl"


# 16. Clack v0.4.0: .clack extension, #! shebang scripts, and clack -e instant eval
if "$CLACK" -e 'println!("eval={}", 6 * 7)' | grep -q "eval=42"; then
  pass "v04/eval-inline-snippet"
else
  fail "v04/eval-inline-snippet"
fi

cat << EOF > "$TMP/script.clack"
#!$CLACK
fn main() {
    let args = std::env::args();
    println!("clack_ext={} arg={}", args.len(), args[1]);
}
EOF
chmod +x "$TMP/script.clack"
if "$TMP/script.clack" ok42 | grep -q "clack_ext=2 arg=ok42"; then
  pass "v04/clack-extension-and-shebang"
else
  fail "v04/clack-extension-and-shebang"
fi

echo "=== Summary: $PASS passed, $FAIL failed ==="
[ "$FAIL" -eq 0 ]
