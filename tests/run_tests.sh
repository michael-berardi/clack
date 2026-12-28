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

sha256() { if command -v shasum >/dev/null; then shasum -a 256 "$1"; else sha256sum "$1"; fi; }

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
const LIMIT: i64 = 99 + 1;
fn f(x: i64) -> bool { match x { LIMIT @ 1 => true, _ => false } }
fn main() { let _ = f(1); }
CL
expect_diag "trust/rattle-hole-pattern-shadow-const (CL5001)" CL5001 "$CLACK" check --json "$TMP/shadow.cl"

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
hash1="$(sha256 "$TMP/cache_bin" | awk '{print $1}')"
cat << 'CL' > "$TMP/cache_a.cl"
fn main() { println!("version-2"); }
CL
"$CLACK" build -o "$TMP/cache_bin" --emit-evidence "$TMP/ev2.json" "$TMP/cache_a.cl"
out2="$("$TMP/cache_bin")"
hash2="$(sha256 "$TMP/cache_bin" | awk '{print $1}')"
if [ "$out1" = "version-1" ] && [ "$out2" = "version-2" ] && [ "$hash1" != "$hash2" ] \
   && grep -q "\"binary_sha256\":\"$hash2\"" "$TMP/ev2.json"; then
  pass "trust/stale-cache-invalidation + binary-sha256-evidence-binding"
else
  fail "trust/stale-cache-invalidation + binary-sha256-evidence-binding"
fi

# 6b. The C toolchain's own environment is part of the cache key: a changed value is never answered from the cache.
cache_line() { "$CLACK" build -v -o "$TMP/env_bin" "$TMP/cache_a.cl" 2>&1 | grep -o 'cache \(hit\|miss\) [0-9a-f]*'; }
env_plain="$(cache_line)"
env_new="$TMP/no-such-lib-$$-$RANDOM" # a value no earlier run can have cached
env_changed="$(LIBRARY_PATH="$env_new" cache_line)"
env_again="$(LIBRARY_PATH="$env_new" cache_line)"
env_ok=1
case "$env_plain" in "cache hit "?*) ;; *) env_ok=0 ;; esac
case "$env_changed" in "cache miss "?*) ;; *) env_ok=0 ;; esac
[ "$env_again" = "cache hit ${env_changed#cache miss }" ] || env_ok=0
if [ "$(uname -s)" = Darwin ]; then
  MACOSX_DEPLOYMENT_TARGET=13.0 "$CLACK" build -o "$TMP/env_bin" "$TMP/cache_a.cl"
  otool -l "$TMP/env_bin" | grep -q 'minos 13.0' || env_ok=0
fi
if [ "$env_ok" = 1 ]; then pass "trust/toolchain-environment-is-in-the-cache-key"; else fail "trust/toolchain-environment-is-in-the-cache-key ($env_plain; $env_changed; $env_again)"; fi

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
  if bash "$ts" >"$TMP/trust.log" 2>&1; then
    pass "trust-script/$tname"
  else
    fail "trust-script/$tname"
    { grep '^FAIL' "$TMP/trust.log" || tail -8 "$TMP/trust.log"; } | head -8 | cut -c1-400 | sed 's/^/         /'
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
NET_DIR=$(mktemp -d)  # not in the project: a folder shared with a virtual machine holds no sockets
NET_PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); p=s.getsockname()[1]; s.close(); print(p)')
if "$CLACK" run "$TMP/v03_net.cl" -- "$NET_PORT" "$NET_DIR/test.sock" > "$TMP/v03_net.log" 2>&1 && grep -q "v03_net=ok" "$TMP/v03_net.log"; then
  pass "v03/net-tcp-and-unix-sockets"
else
  cat "$TMP/v03_net.log"
  fail "v03/net-tcp-and-unix-sockets"
fi
rm -rf "$NET_DIR"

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
for _ in $(seq 1 200); do [ -s "$TMP/http_port.txt" ] && break; sleep 0.05; done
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

# The snippet can itself generate code, and the entry point need not have one space after `fn`.
if [ "$("$CLACK" -e 'let text = format!("fn main() {{ {} }}", 42); println!("{}", text)')" = 'fn main() { 42 }' ] &&
   [ "$("$CLACK" -e '/* fn main() */ fn main_text() -> i64 { 7 } println!("{}", main_text())')" = 7 ] &&
   [ "$("$CLACK" eval 'fn /* entry */ main() { println!("entry"); }')" = entry ]; then
  pass "eval/recognize-main-by-tokens"
else
  fail "eval/recognize-main-by-tokens"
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

# 17. Clack v0.4.2: concurrent timed run_batch (no setpgid EPERM race) & std::fs::append_str
cat << 'CL' > "$TMP/v042_regressions.cl"
fn main() {
    // 1. Concurrent timed batch stress: 64 parallel timed commands must all exit 0 with zero EPERM
    let mut cmds = String::from("[");
    let mut i: i64 = 0;
    while i < 64 {
        if i > 0 { cmds.push_str(","); }
        cmds.push_str("{\"cmd\":\"echo ok\",\"timeout_ms\":5000}");
        i = i + 1;
    }
    cmds.push_str("]");
    let out = std::process::run_batch(cmds, 8);
    let arr = std::json::parse(out).unwrap();
    assert_eq!(arr.len(), 64);
    let mut k: usize = 0;
    while k < arr.len() {
        let item = arr.at(k);
        assert!(item.get("ok").as_bool());
        assert_eq!(item.get("exit_code").as_i64(), 0);
        k = k + 1;
    }

    // 2. O(1) std::fs::append_str
    let args = std::env::args();
    let f = args[1].clone();
    assert!(std::fs::append_str(f.clone(), "line1\n").is_ok());
    assert!(std::fs::append_str(f.clone(), "line2\n").is_ok());
    assert_eq!(std::fs::read_to_string(f).unwrap(), "line1\nline2\n");
    println!("v042_regressions=ok");
}
CL
if "$CLACK" run "$TMP/v042_regressions.cl" -- "$TMP/append_test.txt" | grep -q "v042_regressions=ok"; then
  pass "v042/concurrent-timed-batch-no-eperm + fs::append_str"
else
  fail "v042/concurrent-timed-batch-no-eperm + fs::append_str"
fi


# 18. Clack v0.5.0: Soundness holes (Astra + Fable 5.2 audit regressions)
cat << 'CL' > "$TMP/v050_hole1_shadow.clack"
const LIMIT: i64 = 100;
fn main() {
    let arr: [i64; 10] = [0; 10];
    {
        let LIMIT: i64 = 3;
        assert_eq!(arr[LIMIT], 0);
    }
    // Outside inner block, LIMIT refers to const 100 — MUST NOT elide bounds check!
    let _x = arr[LIMIT];
}
CL
if "$CLACK" build -o "$TMP/v050_hole1_bin" "$TMP/v050_hole1_shadow.clack" 2>/dev/null \
   && ! "$TMP/v050_hole1_bin" 2>/dev/null; then
  pass "v050/soundness-hole1-stale-local-shadow-traps"
else
  fail "v050/soundness-hole1-stale-local-shadow-traps"
fi

cat << 'CL' > "$TMP/v050_hole2_slice_to_arr.clack"
fn take_slice(s: &[i64]) -> i64 {
    let a: [i64; 100] = s;
    a[99]
}
fn main() {}
CL
expect_diag "v050/soundness-hole2-reject-slice-to-fixed-array (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_hole2_slice_to_arr.clack"

cat << 'CL' > "$TMP/v050_hole3_resize_arr.clack"
fn main() {
    let mut a: [i64; 2] = [1, 2];
    a.pop();
}
CL
expect_diag "v050/soundness-hole3-reject-resize-fixed-array (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_hole3_resize_arr.clack"

cat << 'CL' > "$TMP/v050_hole4_short_circuit.clack"
fn bump(x: &mut i64) -> bool {
    *x = 99;
    true
}
fn main() {
    let a: [i64; 4] = [1, 2, 3, 4];
    let mut i: i64 = 0;
    if i < 4 && bump(&mut i) {
        let _v = a[i];
    }
}
CL
if "$CLACK" build -o "$TMP/v050_hole4_bin" "$TMP/v050_hole4_short_circuit.clack" 2>/dev/null \
   && ! "$TMP/v050_hole4_bin" 2>/dev/null; then
  pass "v050/soundness-hole4-short-circuit-side-effect-traps"
else
  fail "v050/soundness-hole4-short-circuit-side-effect-traps"
fi

cat << 'CL' > "$TMP/v050_hole5_eval_order.clack"
fn bump_ret(x: &mut i64) -> i64 {
    *x = 2;
    42
}
fn main() {
    let mut a: Vec<i64> = vec![10, 20, 30];
    let mut i: i64 = 0;
    // LHS index (0) evaluated before RHS (mutates i to 2, returns 42)
    a[i] = bump_ret(&mut i);
    assert_eq!(a[0], 42);
    assert_eq!(a[2], 30);
    // Repeated array evaluates initializer once
    let mut c: i64 = 0;
    let r = [bump_ret(&mut c); 3];
    assert_eq!(c, 2);
    assert_eq!(r.len(), 3);
    assert_eq!(r[2], 42);
    println!("hole5=ok");
}
CL
if "$CLACK" run "$TMP/v050_hole5_eval_order.clack" | grep -q "hole5=ok"; then
  pass "v050/soundness-hole5-eval-order-and-repeat-once"
else
  fail "v050/soundness-hole5-eval-order-and-repeat-once"
fi

cat << 'CL' > "$TMP/v050_hole6_mixed_sign.clack"
fn bad_cmp(x: i32, u: u32) -> bool {
    x >= u + 0
}
fn main() {}
CL
expect_diag "v050/soundness-hole6-reject-mixed-sign-cmp (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_hole6_mixed_sign.clack"

cat << 'CL' > "$TMP/v050_hole9_unwrap_total.clack"
#[total]
fn bad(x: Option<i64>) -> i64 {
    x.unwrap()
}
fn main() {}
CL
expect_diag "v050/soundness-hole9-reject-unwrap-in-total (CL3101)" CL3101 "$CLACK" check --json "$TMP/v050_hole9_unwrap_total.clack"

cat << 'CL' > "$TMP/v050_forbid_unsafe.clack"
#![forbid(unsafe_code)]
fn main() {
    unsafe {
        let _x = 1;
    }
}
CL
expect_diag "v050/line1-inner-attr-forbid-unsafe (CL3105)" CL3105 "$CLACK" check --json "$TMP/v050_forbid_unsafe.clack"

python3 -c 'open("'"$TMP"'/v050_bidi.clack","w",encoding="utf-8").write("fn main() { // \u202e evil\n}\n")'
expect_diag "v050/reject-trojan-source-bidi-unicode (CL1002)" CL1002 "$CLACK" check --json "$TMP/v050_bidi.clack"

cat << 'CL' > "$TMP/v050_struct_ord.clack"
struct Pt { x: i64 }
fn main() {
    let a = Pt { x: 1 };
    let b = Pt { x: 2 };
    let _c = a < b;
}
CL
expect_diag "v050/reject-aggregate-ordering-cmp (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_struct_ord.clack"

# Honest assurance level: runtime_checked > 0 must NOT report contract-verified
cat << 'CL' > "$TMP/v050_honest_assurance.clack"
fn add_unchecked(a: i64, b: i64) -> i64
    ensures { result == a + b }
{
    a + b
}
fn main() { println!("{}", add_unchecked(1, 2)); }
CL
if "$CLACK" verify --json --emit-evidence "$TMP/v050_honest.ev.json" "$TMP/v050_honest_assurance.clack" > "$TMP/v050_verify.json" \
   && grep -q '"assurance_level":"checked"' "$TMP/v050_honest.ev.json" \
   && grep -q '"assurance_level":"checked"' "$TMP/v050_verify.json"; then
  pass "v050/honest-assurance-level-and-verify-json-summary"
else
  fail "v050/honest-assurance-level-and-verify-json-summary"
fi

# 19. Clack v0.5.0: ML formats (f16/bf16/fp8), SIMD kernels, math, FTZ/DAZ, mmap, O(1) SipHash Map, Atomics, SHM, embedded NUL, JSON array_set
cat << 'CL' > "$TMP/v050_ml_and_systems.clack"
fn main() {
    // 1. Subnormal float literals & f32 suffix preservation
    let sub32: f32 = 1.0e-40f32;
    let sub64: f64 = 1.0e-320;
    assert!(std::math::isfinite(sub32));
    assert!(std::math::isfinite(sub64));

    // 2. Expanded typed std::math (exp, log, tanh, erf, erfc, fma)
    let e1: f64 = std::math::exp(0.0);
    assert!(std::math::abs(e1 - 1.0) < 1.0e-12);
    let g0: f64 = std::math::erf(0.0);
    assert!(std::math::abs(g0) < 1.0e-12);
    let fma_v: f64 = std::math::fma(2.0, 3.0, 4.0);
    assert!(std::math::abs(fma_v - 10.0) < 1.0e-12);
    let t0: f32 = std::math::tanh(0.0f32);
    assert!(std::math::abs(t0) < 1.0e-6f32);

    // 3. Hardware FTZ/DAZ denormal control
    let prev_ftz = std::float::get_flush_denormals();
    assert!(std::float::set_flush_denormals(true));
    assert!(std::float::get_flush_denormals());
    assert!(std::float::set_flush_denormals(prev_ftz));

    // 4. Sub-32-bit ML formats: f16, bf16, fp8_e4m3, fp8_e5m2
    let h = std::ml::f32_to_f16(1.5f32);
    assert!(std::math::abs(std::ml::f16_to_f32(h) - 1.5f32) < 1.0e-4f32);
    let b = std::ml::f32_to_bf16(-3.25f32);
    assert!(std::math::abs(std::ml::bf16_to_f32(b) + 3.25f32) < 1.0e-3f32);
    let e4 = std::ml::f32_to_fp8_e4m3(6.0f32);
    assert!(std::math::abs(std::ml::fp8_e4m3_to_f32(e4) - 6.0f32) < 0.25f32);
    let e5 = std::ml::f32_to_fp8_e5m2(8.0f32);
    assert!(std::math::abs(std::ml::fp8_e5m2_to_f32(e5) - 8.0f32) < 0.5f32);

    // 5. SIMD quantized & FP32 ML kernels
    let va: Vec<f32> = vec![1.0f32, 2.0f32, 3.0f32, 4.0f32];
    let vb: Vec<f32> = vec![5.0f32, 6.0f32, 7.0f32, 8.0f32];
    let d32 = std::ml::dot_f32(va.clone(), vb.clone());
    assert!(std::math::abs(d32 - 70.0f32) < 1.0e-4f32);

    let qi: Vec<i8> = vec![2i8, -3i8, 4i8, 5i8];
    let qj: Vec<i8> = vec![1i8, 2i8, -1i8, 3i8];
    assert_eq!(std::ml::dot_i8(qi.clone(), qj), 7);
    let q8d = std::ml::dot_q8_f32(qi.clone(), 0.5f32, va.clone());
    assert!(std::math::abs(q8d - 14.0f32) < 1.0e-4f32);

    let dq = std::ml::dequant_i8_f32(qi, 0.5f32, 0.0f32);
    assert_eq!(dq.len(), 4);
    assert!(std::math::abs(dq[0] - 1.0f32) < 1.0e-4f32);

    let mm = std::ml::matmul_f32(vec![1.0f32, 2.0f32, 3.0f32, 4.0f32], vec![5.0f32, 6.0f32, 7.0f32, 8.0f32], 2, 2, 2);
    assert!(std::math::abs(mm[0] - 19.0f32) < 1.0e-4f32);
    assert!(std::math::abs(mm[3] - 50.0f32) < 1.0e-4f32);

    let sm = std::ml::softmax_f32(vec![1.0f32, 2.0f32, 3.0f32]);
    let sm_sum = sm[0] + sm[1] + sm[2];
    assert!(std::math::abs(sm_sum - 1.0f32) < 1.0e-5f32);
    let gl = std::ml::gelu_f32(vec![0.0f32, 1.0f32]);
    assert!(std::math::abs(gl[0]) < 1.0e-5f32);
    let sl = std::ml::silu_f32(vec![0.0f32, 1.0f32]);
    assert!(std::math::abs(sl[0]) < 1.0e-5f32);

    // 6. Zero-copy mmap weight loading
    let args = std::env::args();
    let wf = args[1].clone();
    let mh = std::fs::mmap_open(wf);
    assert!(mh > 0);
    assert_eq!(std::fs::mmap_len(mh), 16);
    assert!(std::fs::mmap_advise(mh, 1));
    let mf = std::fs::mmap_read_f32(mh, 0, 4);
    assert_eq!(mf.len(), 4);
    assert!(std::math::abs(mf[0] - 1.0f32) < 1.0e-6f32);
    assert!(std::math::abs(mf[3] - 4.0f32) < 1.0e-6f32);
    std::fs::mmap_close(mh);

    // 7. HashDoS-proof O(1) SipHash-2-4 ClackMap (2000 keys, order-preserving)
    let mut mp: Map<String, i64> = Map::new();
    let mut k: i64 = 0;
    while k < 2000 {
        mp.insert(format!("k{}", k), k * 3);
        k = k + 1;
    }
    assert_eq!(mp.len(), 2000);
    assert_eq!(mp.get("k1999").unwrap(), 5997);
    assert!(mp.remove("k500"));
    assert!(!mp.contains_key("k500"));
    assert_eq!(mp.len(), 1999);

    // 8. C11 Atomics + hardware parallelism + JSON array_set + embedded NUL string
    assert!(std::thread::available_parallelism() >= 1);
    let at = std::sync::atomic_new(10);
    assert_eq!(std::sync::atomic_fetch_add(at, 5, 0), 10); // Relaxed
    assert_eq!(std::sync::atomic_load(at, 4), 15);          // SeqCst
    assert!(std::sync::atomic_cas(at, 15, 42, 3));          // AcqRel
    assert_eq!(std::sync::atomic_load(at, 1), 42);          // Acquire
    std::sync::atomic_drop(at);

    let mut j = std::json::parse("[1, 2, 3]").unwrap();
    j[1] = Json::str("replaced");
    assert_eq!(j[1].as_str(), "replaced");

    let nul_s = "a\0b";
    assert_eq!(nul_s.len(), 3);
    let nb = nul_s.as_bytes();
    assert_eq!(nb.len(), 3);
    assert_eq!(nb[1], 0u8);

    // 9. Shared memory IPC
    let shm_name = format!("/clk_{}", std::time::monotonic_ns() % 1000000);
    let sh = std::ipc::shm_create(shm_name.clone(), 64);
    assert!(sh > 0);
    assert!(std::ipc::shm_write(sh, 0, vec![7u8, 8u8, 9u8, 10u8]));
    let sh2 = std::ipc::shm_open(shm_name.clone());
    assert!(sh2 > 0);
    let got = std::ipc::shm_read(sh2, 0, 4);
    assert_eq!(got.len(), 4);
    assert_eq!(got[3], 10u8);
    std::ipc::shm_close(sh2);
    std::ipc::shm_close(sh);
    assert!(std::ipc::shm_unlink(shm_name));

    println!("v050_ml_and_systems=ok");
}
CL
python3 -c 'import struct; open("'"$TMP"'/weights.bin","wb").write(struct.pack("<4f", 1.0, 2.0, 3.0, 4.0))'
if "$CLACK" run "$TMP/v050_ml_and_systems.clack" -- "$TMP/weights.bin" | grep -q "v050_ml_and_systems=ok"; then
  pass "v050/ml-formats-simd-math-ftz-mmap-siphash-atomics-shm"
else
  fail "v050/ml-formats-simd-math-ftz-mmap-siphash-atomics-shm"
fi

# 20. Clack v0.5.0: Verified cdylib loaded directly from Python ctypes (with full contract-verified evidence!)
cat << 'CL' > "$TMP/pyext.clack"
#[no_mangle]
#[total]
pub extern "C" fn clack_clamp(x: i64, lo: i64, hi: i64) -> i64
    requires { lo <= hi }
    ensures { result >= lo && result <= hi }
{
    if x < lo { lo } else if x > hi { hi } else { x }
}
CL
CDYLIB_EXT="so"
case "$(uname -s)" in Darwin) CDYLIB_EXT="dylib" ;; esac
if "$CLACK" build --release --strict --crate-type cdylib -o "$TMP/libpyext.$CDYLIB_EXT" --emit-evidence "$TMP/pyext.ev.json" "$TMP/pyext.clack" \
   && grep -q '"assurance_level":"contract-verified"' "$TMP/pyext.ev.json" \
   && python3 -c "import ctypes; lib = ctypes.CDLL('$TMP/libpyext.$CDYLIB_EXT'); lib.clack_clamp.argtypes=[ctypes.c_int64]*3; lib.clack_clamp.restype=ctypes.c_int64; assert lib.clack_clamp(99, 0, 10) == 10 and lib.clack_clamp(-5, 0, 10) == 0 and lib.clack_clamp(4, 0, 10) == 4"; then
  pass "v050/verified-cdylib-python-ctypes-interop"
else
  fail "v050/verified-cdylib-python-ctypes-interop"
fi


cat << 'CL' > "$TMP/v050_hole7_method_loan.clack"
struct Buf { v: i64 }
impl Buf {
    fn me(&self) -> &Buf { self }
}
fn bad() -> &Buf {
    let b = Buf { v: 7 };
    b.me()
}
fn main() {}
CL
expect_diag "v050/soundness-hole7-method-receiver-loan-escapes (CL4005)" CL4005 "$CLACK" check --json "$TMP/v050_hole7_method_loan.clack"

cat << 'CL' > "$TMP/v050_hole8_linear_join.clack"
#[linear]
struct Tok { id: i64 }
fn eat(t: Tok) {}
fn partial(c: bool) {
    let t = Tok { id: 1 };
    if c { eat(t); }
}
fn main() {}
CL
expect_diag "v050/soundness-hole8-linear-partial-consume (CL4001)" CL4001 "$CLACK" check --json "$TMP/v050_hole8_linear_join.clack"

if "$CLACK" build --release --strip -o "$TMP/v050_stripped" examples/hello \
   && "$TMP/v050_stripped" | grep -q "Hello"; then
  pass "v050/release-strip-binary"
else
  fail "v050/release-strip-binary"
fi


# 21. Post-patch review regressions (Fable 5.2 + GPT-6.3 Astra findings)
cat << 'CL' > "$TMP/v050_r1_stale_bounds.clack"
fn main() {
    let mut v: Vec<i64> = vec![0; 100];
    v[50] = { v = vec![1, 2]; 7 };
}
CL
if "$CLACK" build -o "$TMP/v050_r1_bin" "$TMP/v050_r1_stale_bounds.clack" 2>/dev/null \
   && ! "$TMP/v050_r1_bin" 2>/dev/null; then
  pass "v050/review-r1-indexed-store-rechecks-bounds-after-rhs"
else
  fail "v050/review-r1-indexed-store-rechecks-bounds-after-rhs"
fi

cat << 'CL' > "$TMP/v050_r2_range_bound.clack"
fn main() {
    let mut n: i64 = 2;
    for i in 0..n {
        let _x = 4 / n;
        n = 0;
    }
}
CL
if "$CLACK" build -o "$TMP/v050_r2_bin" "$TMP/v050_r2_range_bound.clack" 2>/dev/null \
   && ! "$TMP/v050_r2_bin" 2>/dev/null; then
  pass "v050/review-r2-range-for-snapshots-bound-no-div0-elision"
else
  fail "v050/review-r2-range-for-snapshots-bound-no-div0-elision"
fi

cat << 'CL' > "$TMP/v050_r3_loop_var_shadow.clack"
const LIMIT: i64 = 100;
fn main() {
    let a: [i64; 10] = [0; 10];
    for LIMIT in 5..5 { }
    let mut i: i64 = 0;
    while i < LIMIT {
        let _v = a[i];
        i = i + 1;
    }
}
CL
if "$CLACK" build -o "$TMP/v050_r3_bin" "$TMP/v050_r3_loop_var_shadow.clack" 2>/dev/null \
   && ! "$TMP/v050_r3_bin" 2>/dev/null; then
  pass "v050/review-r3-for-loop-var-dropped-at-exit"
else
  fail "v050/review-r3-for-loop-var-dropped-at-exit"
fi

cat << 'CL' > "$TMP/v050_r4_clone_no_loan.clack"
fn main() {
    let mut v: Vec<i64> = vec![1, 2, 3];
    let w = v.clone();
    v.push(4);
    assert_eq!(w.len(), 3);
    assert_eq!(v.len(), 4);
    let mut c: i64 = 0;
    let rep = vec![{ c = c + 1; 9 }; 3];
    assert_eq!(c, 1);
    assert_eq!(rep.len(), 3);
    println!("r4_ok");
}
CL
if "$CLACK" run "$TMP/v050_r4_clone_no_loan.clack" | grep -q "r4_ok"; then
  pass "v050/review-r4-clone-no-spurious-loan + vec-repeat-once"
else
  fail "v050/review-r4-clone-no-spurious-loan + vec-repeat-once"
fi

cat << 'CL' > "$TMP/v050_r5_slice_clear.clack"
fn bad(s: &mut [i64]) {
    s.clear();
}
fn main() {}
CL
expect_diag "v050/review-r5-reject-slice-resize (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_r5_slice_clear.clack"

cat << 'CL' > "$TMP/v050_r6_narrow_cmp.clack"
fn bad(x: i32, y: i64) -> bool {
    x >= y + 0
}
fn main() {}
CL
expect_diag "v050/review-r6-reject-same-sign-narrowing (CL3003)" CL3003 "$CLACK" check --json "$TMP/v050_r6_narrow_cmp.clack"

cat << 'CL' > "$TMP/v050_r7_ml_elem_size.clack"
fn main() {
    let a: Vec<u8> = vec![1u8, 2u8, 3u8, 4u8];
    let _b = std::ml::f32_to_bytes(a);
}
CL
if "$CLACK" build -o "$TMP/v050_r7_bin" "$TMP/v050_r7_ml_elem_size.clack" 2>/dev/null \
   && ! "$TMP/v050_r7_bin" 2>/dev/null; then
  pass "v050/review-r7-ml-elem-size-mismatch-traps"
else
  fail "v050/review-r7-ml-elem-size-mismatch-traps"
fi


cat << 'CL' > "$TMP/v050_r8_proj_indexed_store.clack"
struct P { x: i64 }
fn main() {
    let mut v: Vec<P> = vec![P { x: 0 }; 100];
    v[50].x = { v = vec![P { x: 1 }]; 7 };
}
CL
if "$CLACK" build -o "$TMP/v050_r8_bin" "$TMP/v050_r8_proj_indexed_store.clack" 2>/dev/null \
   && ! "$TMP/v050_r8_bin" 2>/dev/null; then
  pass "v050/review-r8-projected-indexed-store-rechecks-bounds"
else
  fail "v050/review-r8-projected-indexed-store-rechecks-bounds"
fi

# Decimal numbers are rounded after each step, as in Rust: a fused `a * b + c` gives 5.551115123125783e-17 here.
cat << 'CL' > "$TMP/v062_rounding.clack"
fn f(a: f64, b: f64, c: f64) -> f64 { a * b + c }
fn main() {
    let mut last = 0.0;
    for _ in 0..3 { last = f(0.1, 10.0, -1.0); }
    println!("{} {} {:?}", f(0.1, 10.0, -1.0), last, (0.1).mul_add(10.0, -1.0));
}
CL
rounding=""
for cc in "${CC:-}" clang gcc; do
  for mode in "" --release; do
    [ -z "$cc" ] || command -v "$cc" >/dev/null || continue
    rounding+="$(CC="$cc" "$CLACK" run $mode "$TMP/v062_rounding.clack" 2>&1);"
  done
done
if [ -n "$rounding" ] && [ -z "${rounding//0 0 5.551115123125783e-17;/}" ]; then pass "v062/rounding-is-the-same-with-every-c-compiler"; else echo "    got $rounding"; fail "v062/rounding-is-the-same-with-every-c-compiler"; fi

# On Linux gcc makes the small programs without a loop, clang all others, and CC decides if it is set.
if [ "$(uname -s)" = Linux ] && command -v gcc >/dev/null && command -v clang >/dev/null; then
  printf 'fn main() {\n    println!("small");\n}\n' > "$TMP/v062_small.clack"
  printf 'fn main() {\n    let mut s = 0;\n    for i in 0..10 { s = s + i; }\n    println!("{}", s);\n}\n' > "$TMP/v062_loop.clack"
  { for i in $(seq 40); do printf 'fn f%d(a: i64) -> i64 {\n    if a > %d { println!("more {}", a); a * %d } else { println!("less {}", a); a - 1 }\n}\n' "$i" "$i" "$i"; done
    echo 'fn main() {'; for i in $(seq 40); do echo "    println!(\"{}\", f$i(20));"; done; echo '}'; } > "$TMP/v062_long.clack"
  made_by() { (unset CC; [ -z "$2" ] || export CC="$2"; "$CLACK" build -v --release --no-cache -o "$TMP/v062_bin" "$1" 2>&1 >/dev/null | sed -n 's/^+ \(gcc\|clang\) .*/\1/p' | sort -u | tr '\n' ' '); }
  got="$(made_by "$TMP/v062_small.clack" "")$(made_by "$TMP/v062_loop.clack" "")$(made_by "$TMP/v062_long.clack" "")$(made_by "$TMP/v062_small.clack" clang)$(CLACK_LINKER=system made_by "$TMP/v062_small.clack" "")"
  if [ "$got" = "gcc clang clang clang clang " ]; then pass "v062/linux-picks-the-compiler-that-is-ready-first"; else echo "    got $got"; fail "v062/linux-picks-the-compiler-that-is-ready-first"; fi
fi

# A name or a method that is not there is one error: nothing that only follows from it is said.
only_errors() {  # label, file, number of errors, texts that must be there
  local label="$1" out rc=0; out="$("$CLACK" check "$2" 2>&1)" || rc=$?; local want="$3"; shift 3
  local ok=1; [ "$rc" -ne 0 ] && [ "$(grep -c '^error\[' <<<"$out")" -eq "$want" ] || ok=0
  for text in "$@"; do grep -qF -- "$text" <<<"$out" || ok=0; done
  if [ "$ok" = 1 ]; then pass "$label"; else echo "$out"; fail "$label"; fi
}
cat << 'CL' > "$TMP/poison_call.cl"
struct P { a: i64 }
fn take(x: i64) -> i64 { x }
fn main() {
    let r = std::http::post("u", "b");
    match r { Ok(x) => println!("{}", x), Err(e) => println!("{}", e) }
    let v: Result<i64, String> = serde_json::from_str(&r).unwrap();
    let a: i64 = r;
    let b = r + 1;
    let c = r.field;
    let d = r[0];
    for y in r { println!("{}", y); }
    if r.is_ok() { take(r); }
    let p = P { a: r };
    let q = r?;
    if let Ok(k) = r { k.zzz(); }
    println!("{} {}", r.unwrap().foo().bar, r as u8);
}
CL
only_errors "diag/unknown-call-does-not-cascade" "$TMP/poison_call.cl" 1 "Did you mean \`http::post_json\`?"
printf 'fn main() {\n    println("hi");\n    panic("x");\n}\n' > "$TMP/poison_macro.cl"
only_errors "diag/macro-without-bang" "$TMP/poison_macro.cl" 2 'Did you mean `println!(...)`? `println` is a macro' 'Did you mean `panic!(...)`? `panic` is a macro'
printf 'fn main() {\n    let r = std::fs::write_file("a", "b");\n    match r { Ok(x) => println!("{}", x), Err(e) => println!("{}", e) }\n}\n' > "$TMP/poison_fs.cl"
only_errors "diag/unknown-fs-function" "$TMP/poison_fs.cl" 1 'Did you mean `fs::write`?'
cat << 'CL' > "$TMP/poison_chain.cl"
fn main() {
    let d = std::fs::read_dir(".").unwrap();
    for e in d {
        println!("{}", e.unwrap().path().display().to_lowercase().len());
    }
}
CL
only_errors "diag/missing-method-chain" "$TMP/poison_chain.cl" 1 "String has no method 'path'" "add #![rust_std] for Rust DirEntry"
cat << 'CL' > "$TMP/std_dir.cl"
use std::path::Path;
fn take(s: String) {}
fn main() {
    for e in std::fs::read_dir(".").unwrap() {
        take(e.unwrap());
    }
}
CL
only_errors "diag/rust-std-read-dir-mismatch" "$TMP/std_dir.cl" 1 "found DirEntry__std" "Rust std mode is active in this file"
cat << 'CL' > "$TMP/poison_struct.cl"
struct Node { a: i64 }
fn main() {
    let n = Node { a: 1 };
    println!("{}", n.attr("x").unwrap_or("").to_lowercase());
}
CL
only_errors "diag/missing-struct-method-chain" "$TMP/poison_struct.cl" 1 '`Node` has no method `attr`'


printf 'fn f() -> ! { println!("fell"); }\nfn main() { f(); }\n' > "$TMP/never_fall.cl"
only_errors "diag/never-fallthrough" "$TMP/never_fall.cl" 1 "a function that never returns"
printf 'fn f() -> ! { return; }\nfn main() { f(); }\n' > "$TMP/never_ret.cl"
only_errors "diag/never-return-stmt" "$TMP/never_ret.cl" 1 "a function that never returns"
cat << 'CL' > "$TMP/never_ok.cl"
fn d() -> ! { panic!("boom"); }
fn take(_x: i64) {}
fn f1() -> ! { let _x: i64 = d(); }
fn f2() -> ! { let _ = std::process::exit(4); }
fn f3(n: i64) -> ! { let _c = match n { 0 => panic!("a"), _ => panic!("b") }; }
fn f4() -> ! { take(d()); }
fn main() {}
CL
if "$CLACK" check "$TMP/never_ok.cl" >/dev/null 2>&1; then
  pass "diag/never-diverging-let-and-call"
else
  fail "diag/never-diverging-let-and-call"
fi
printf 'fn main() {\n    let v = unknown_fn();\n    for x in v { println!("{}", x.parse_i64().unwrap()); }\n}\n' > "$TMP/err_elem.cl"
only_errors "diag/elem-err-no-cascade" "$TMP/err_elem.cl" 1 "undefined function"
eval_err=$("$CLACK" -e 'let x: i64 = "bad";' 2>&1 || true)
if printf '%s' "$eval_err" | grep -q -- '--> <eval>:1:'; then
  pass "eval/line-number-preserved"
else
  fail "eval/line-number-preserved"
fi
if bash "$ROOT/tests/cached-run.sh" "$CLACK" >"$TMP/cached_run.log" 2>&1; then
  pass "cached-run"
else
  fail "cached-run"
  tail -8 "$TMP/cached_run.log" | sed 's/^/         /'
fi

echo "=== Summary: $PASS passed, $FAIL failed ==="
[ "$FAIL" -eq 0 ]
