#!/usr/bin/env bash
# Fast in-memory Mach-O runner (clack-host) on macOS Apple Silicon (arm64):
# tests cold/warm `clack -e` and ephemeral `clack run`, runtime features, TLS/threads,
# panics, stdin, argv forwarding, entitlement isolation, fail-closed validation (247),
# and transparent fallbacks (CLACK_NO_HOST=1, --release, http module, thread_local!).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CLACK="${CLACK:-$ROOT/build/clack}"
case "$CLACK" in /*) ;; *) CLACK="$PWD/$CLACK";; esac
HOST="$(dirname "$CLACK")/clack-host"

if [ "$(uname -s)-$(uname -m)" != "Darwin-arm64" ]; then
    echo "skip fast_eval_host (macOS arm64 only)"
    exit 0
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/clack-fast-host.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
ulimit -c 0

fail() { echo "FAIL fast_eval_host: $*" >&2; exit 1; }
new_cache() { mktemp -d "$WORK/cas.XXXXXX"; }

[ -x "$HOST" ] || fail "clack-host binary missing beside $CLACK"

# 1. Entitlement isolation: allow-jit ONLY on clack-host, NEVER on clack.
if codesign -d --entitlements - "$CLACK" 2>&1 | grep -q "com.apple.security.cs.allow-jit"; then
    fail "clack itself MUST NOT carry com.apple.security.cs.allow-jit"
fi
codesign -d --entitlements - "$HOST" 2>&1 | grep -q "com.apple.security.cs.allow-jit" \
    || fail "clack-host missing com.apple.security.cs.allow-jit entitlement"
echo "ok   entitlement isolation (allow-jit only on clack-host)"

# 2. Cold clack -e: println! (verify clack-host actually ran via -v)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -v -e 'println!("hello host {}", 6 * 7);' 2>err)" \
    || fail "println! failed: $(cat err)"
[ "$out" = "hello host 42" ] || fail "println! output: $out"
grep -Fq "clack-host" err || fail "expected clack-host invocation in -v log: $(cat err)"
ABI="$(sed -n 's/^.*clack-host --abi \([0-9a-f]\{64\}\) .*$/\1/p' err)"
[ ${#ABI} -eq 64 ] || fail "clack does not tell clack-host its runtime: $(cat err)"
if grep -Fq "requested fallback" err; then fail "clack-host refused a plain program: $(cat err)"; fi
echo "ok   cold -e println! via clack-host"

# 3. Cold clack -e: serde_json
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e '
let v: serde_json::Value = serde_json::from_str("{\"a\":1,\"b\":[2,3],\"s\":\"hi\"}").unwrap();
let s = serde_json::to_string(&v).unwrap();
println!("{}|{}", v["b"][1], s.contains("\"hi\""));
')" || fail "serde_json failed"
[ "$out" = "3|true" ] || fail "serde_json output: $out"
echo "ok   cold -e serde_json"

# 4. Cold clack -e: std::fs
C="$(new_cache)"
mkdir -p fsdir
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e '
std::fs::write("fsdir/a.txt", "hello world").unwrap();
std::fs::replace_once("fsdir/a.txt", "world", "clack").unwrap();
let txt = std::fs::read_to_string("fsdir/a.txt").unwrap();
let names = std::fs::read_dir_names("fsdir").unwrap();
println!("{}|{}", txt, names.len());
')" || fail "std::fs failed"
[ "$out" = "hello clack|1" ] || fail "std::fs output: $out"
echo "ok   cold -e std::fs"

# 5. Cold clack -e: HashMap + Vec + closures
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e '
use std::collections::HashMap;
let mut m: HashMap<String, i64> = HashMap::new();
m.insert("x".to_string(), 10);
m.insert("y".to_string(), 32);
let base = m.get("x").unwrap() + m.get("y").unwrap();
let mut v: Vec<i64> = vec![5, 1, 4, 2, 3];
v.sort();
let add = |n: i64| n + base;
let mut sum: i64 = 0;
for x in &v { sum += add(*x); }
println!("{}|{}|{}", base, v[0], sum);
')" || fail "HashMap/Vec/closures failed"
[ "$out" = "42|1|225" ] || fail "HashMap/Vec/closures output: $out"
echo "ok   cold -e HashMap, Vec, closures"

# 6. Cold clack -e: std::thread (shared runtime TLS + spawned panic unwind)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e '
let h1 = std::thread::spawn(|| -> i64 {
    let mut acc: i64 = 0;
    for i in 1..101 { acc += i; }
    acc
});
let h2 = std::thread::spawn(|| -> i64 {
    let _s = "owned on panicking thread".to_string();
    panic!("thread boom");
});
let r1 = h1.join().unwrap();
let r2_err = h2.join().is_err();
println!("{}|{}", r1, r2_err);
' 2>/dev/null)" || fail "threads failed"
[ "$out" = "5050|true" ] || fail "threads output: $out"
echo "ok   cold -e std::thread + shared TLS panic handling"

# 7. Cold clack -e: jump table (SUBTRACTOR + UNSIGNED relocations) & static data
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e - <<'CL'
fn pick(x: i64) -> i64 {
    match x {
        0 => 100, 1 => 101, 2 => 102, 3 => 103, 4 => 104,
        5 => 105, 6 => 106, 7 => 107, 8 => 108, 9 => 109,
        10 => 110, 11 => 111, 12 => 112, 13 => 113, 14 => 114,
        _ => -1,
    }
}
fn main() {
    let mut total: i64 = 0;
    for i in 0..16 { total += pick(i); }
    println!("{}", total);
}
CL
)" || fail "jump table failed"
[ "$out" = "1604" ] || fail "jump table output: $out"
echo "ok   cold -e match jump table (SUBTRACTOR+UNSIGNED)"

# 8. Cold clack -e: panic exits 134
C="$(new_cache)"
rc=0
CLACK_CACHE_DIR="$C" "$CLACK" -e 'panic!("kaboom host");' >out 2>err || rc=$?
[ "$rc" -eq 134 ] || fail "expected panic exit 134, got $rc (err: $(cat err))"
grep -Fq "kaboom host" err || fail "missing panic message in stderr: $(cat err)"
echo "ok   cold -e panic exits 134"

# 9. Cold clack -e -: stdin source AND argv forwarding (including --flags)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e - -- alpha --beta "gamma delta" <<'CL'
let args: Vec<String> = std::env::args().skip(1).collect();
println!("{}|{}", args.len(), args.join(","));
CL
)" || fail "stdin -e - + argv forwarding failed"
[ "$out" = "3|alpha,--beta,gamma delta" ] || fail "argv output: $out"
echo "ok   cold -e - stdin + argv forwarding"

# 10. Cold clack -e reading program stdin
C="$(new_cache)"
out="$(printf 'from-pipe\n' | CLACK_CACHE_DIR="$C" "$CLACK" -e 'let s = std::io::read_stdin(); println!("got:{}", s.trim());')" \
    || fail "program stdin read failed"
[ "$out" = "got:from-pipe" ] || fail "program stdin output: $out"
echo "ok   cold -e program reads stdin"

# 11. Warm repeat cache hit + ephemeral clack run invalidation on edit
C="$(new_cache)"
out1="$(CLACK_CACHE_DIR="$C" "$CLACK" -e 'println!("repeat-hit");')" || fail "warm 1 failed"
out2="$(CLACK_CACHE_DIR="$C" "$CLACK" -e 'println!("repeat-hit");')" || fail "warm 2 failed"
[ "$out1" = "repeat-hit" ] && [ "$out2" = "repeat-hit" ] || fail "warm output mismatch"
cat > "$WORK/ephem.cl" <<'CL'
fn main() { println!("v1"); }
CL
[ "$(CLACK_CACHE_DIR="$C" "$CLACK" run "$WORK/ephem.cl")" = "v1" ] || fail "ephem v1"
[ "$(CLACK_CACHE_DIR="$C" "$CLACK" run "$WORK/ephem.cl")" = "v1" ] || fail "ephem v1 warm"
cat > "$WORK/ephem.cl" <<'CL'
fn main() { println!("v2"); }
CL
[ "$(CLACK_CACHE_DIR="$C" "$CLACK" run "$WORK/ephem.cl")" = "v2" ] || fail "ephem v2 after edit"
echo "ok   warm repeat hit + clack run cache invalidation"

# 12. CLACK_NO_HOST=1 fallback (verify clack-host is NOT invoked)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" CLACK_NO_HOST=1 "$CLACK" -v -e 'println!("no-host-ok");' 2>err)" \
    || fail "CLACK_NO_HOST=1 failed: $(cat err)"
[ "$out" = "no-host-ok" ] || fail "CLACK_NO_HOST=1 output: $out"
if grep -Fq "clack-host" err; then fail "CLACK_NO_HOST=1 still invoked clack-host"; fi
echo "ok   CLACK_NO_HOST=1 fallback"

# 13. --release fallback (verify clack-host is NOT invoked)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -v --release -e 'println!("release-ok {}", 21 + 21);' 2>err)" \
    || fail "--release fallback failed: $(cat err)"
[ "$out" = "release-ok 42" ] || fail "--release output: $out"
if grep -Fq "clack-host" err; then fail "--release still invoked clack-host"; fi
echo "ok   --release fallback"

# 14. http module fallback (verify clack skips clack-host and links native libcurl cleanly)
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -v -e '
let r = std::http::get("http://127.0.0.1:1/unreachable");
println!("http_err={}", !r.ok);
' 2>err)" || fail "http module fallback failed: $(cat err)"
[ "$out" = "http_err=true" ] || fail "http fallback output: $out"
if grep -Fq "clack-host" err; then fail "http module still invoked clack-host"; fi
echo "ok   http module fallback"

# 15. Program-local thread_local! transparent fallback via sentinel 247
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$CLACK" -v -e - <<'CL' 2>err
thread_local! {
    static COUNTER: std::cell::Cell<i64> = std::cell::Cell::new(7);
}
fn main() {
    COUNTER.set(COUNTER.get() + 35);
    println!("tls={}", COUNTER.get());
}
CL
)" || fail "thread_local! fallback failed: $(cat err)"
[ "$out" = "tls=42" ] || fail "thread_local! output: $out"
grep -Fq "clack-host requested fallback" err || fail "expected sentinel 247 fallback for local thread_local!: $(cat err)"
echo "ok   thread_local! sentinel 247 transparent fallback"

# 16. Direct clack-host fail-closed validation (must return 247, never crash)
printf 'not a macho' > "$WORK/bad.o"
: > "$WORK/empty.o"
cat > "$WORK/undef.c" <<'C'
extern int clack_nonexistent_symbol_xyz(void);
int main(void) { return clack_nonexistent_symbol_xyz(); }
C
cc -O0 -c "$WORK/undef.c" -o "$WORK/undef.o"
cat > "$WORK/good.c" <<'C'
#include <stdio.h>
int main(void) { puts("ran"); return 3; }
C
cc -O0 -c "$WORK/good.c" -o "$WORK/good.o"
rc=0; out="$("$HOST" --abi "$ABI" "$WORK/good.o")" || rc=$?
[ "$rc:$out" = "3:ran" ] || fail "clack-host does not run a good object: $rc:$out"

for bad in "$WORK/bad.o" "$WORK/empty.o" "$WORK/missing.o" "$CLACK" "$WORK/undef.o"; do
    rc=0
    "$HOST" --abi "$ABI" --ready-fd 9 "$bad" 9> "$WORK/ready" >/dev/null 2>&1 || rc=$?
    [ "$rc" -eq 247 ] || fail "expected fail-closed exit 247 for $bad, got $rc"
    [ ! -s "$WORK/ready" ] || fail "clack-host said that $bad runs"
done
# Another runtime than the one linked into clack-host, or none named: nothing is loaded.
for abi in "--abi ${ABI%?}x" "--abi $(printf '0%.0s' {1..64})" "--abi ${ABI%?}" "--argv0 x"; do
    rc=0; out="$("$HOST" $abi --ready-fd 9 "$WORK/good.o" 9> "$WORK/ready" 2>/dev/null)" || rc=$?
    [ "$rc:$out" = "247:" ] || fail "clack-host ran an object of another runtime ($abi): $rc:$out"
    [ ! -s "$WORK/ready" ] || fail "clack-host said that it runs an object of another runtime ($abi)"
done
rc=0; out="$("$HOST" --abi "$ABI" --ready-fd 9 "$WORK/good.o" 9> "$WORK/ready")" || rc=$?
[ "$rc:$out:$(cat "$WORK/ready")" = "3:ran:1" ] || fail "clack-host does not say that the program runs: $rc:$out:$(cat "$WORK/ready")"
for fd in 8 -1 1 x ""; do
    rc=0; out="$("$HOST" --abi "$ABI" --ready-fd "$fd" "$WORK/good.o" 2>/dev/null 8>&-)" || rc=$?
    [ "$rc:$out" = "247:" ] || fail "clack-host took '$fd' for a ready fd: $rc:$out"
done
echo "ok   direct clack-host fail-closed validation (exit 247)"

# 17. A program that ends with 247 itself runs exactly once: right after it was compiled, from the cache, and from the cached answer.
C="$(new_cache)"
cat > "$WORK/once.cl" <<'CL'
fn main() { println!("once"); std::process::exit(247); }
CL
for round in cold cached "cached again"; do
    for how in eval run; do
        rc=0
        if [ "$how" = eval ]; then CLACK_CACHE_DIR="$C" "$CLACK" -v -e 'println!("once"); std::process::exit(247);' >out 2>err || rc=$?
        else CLACK_CACHE_DIR="$C" "$CLACK" -v run "$WORK/once.cl" >out 2>err || rc=$?; fi
        [ "$rc" -eq 247 ] || fail "exit(247) $how $round: exit status $rc (err: $(cat err))"
        [ "$(cat out)" = "once" ] || fail "exit(247) $how $round did not run exactly once: $(cat out)"
        grep -Fq "clack-host --abi" err || fail "exit(247) $how $round did not use clack-host: $(cat err)"
        if grep -Fq "requested fallback" err; then fail "exit(247) $how $round was taken for a fallback"; fi
    done
done
rc=0; out="$(CLACK_CACHE_DIR="$C" "$CLACK" -e 'println!("once"); std::process::exit(247);' <&-)" || rc=$?
[ "$rc:$out" = "247:once" ] || fail "exit(247) without stdin: $rc:$out"
echo "ok   a program that exits with 247 runs exactly once (cold and cached)"

# 18. A clack-host of another build is refused by what it was made of, and the program still runs, once.
mkdir "$WORK/mixed"
cp "$CLACK" "$WORK/mixed/clack"
LC_ALL=C sed "s/$ABI/$(printf '0%.0s' {1..64})/g" "$HOST" > "$WORK/mixed/clack-host"
chmod +x "$WORK/mixed/clack-host"
codesign --force --sign - --entitlements "$ROOT/compiler/clack-host.entitlements" "$WORK/mixed/clack-host" 2>/dev/null
C="$(new_cache)"
rc=0; out="$(CLACK_CACHE_DIR="$C" "$WORK/mixed/clack" -v -e 'println!("once"); std::process::exit(247);' 2>err)" || rc=$?
[ "$rc:$out" = "247:once" ] || fail "with a clack-host of another build: $rc:$out ($(cat err))"
grep -Fq "clack-host requested fallback" err || fail "a clack-host of another build was not refused: $(cat err)"
echo "ok   clack-host of another runtime is refused"

# 19. CLACK_ROOT_DIR names another runtime than the one in clack-host.
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" CLACK_ROOT_DIR="$ROOT" "$CLACK" -v -e 'println!("root-ok");' 2>err)" || fail "CLACK_ROOT_DIR failed: $(cat err)"
[ "$out" = "root-ok" ] || fail "CLACK_ROOT_DIR output: $out"
if grep -Fq "clack-host" err; then fail "CLACK_ROOT_DIR still invoked clack-host"; fi
out="$(CLACK_CACHE_DIR="$C" CLACK_ROOT_DIR= "$CLACK" -v -e 'println!("root-ok");' 2>err)" || fail "empty CLACK_ROOT_DIR failed: $(cat err)"
grep -Fq "clack-host" err || fail "an empty CLACK_ROOT_DIR kept clack-host away"
echo "ok   CLACK_ROOT_DIR fallback"

# 20. The objects of a long program's parts are kept under what the C compiler is told by its environment, too.
{
    for i in $(seq 1 700); do
        echo "fn f$i(x: i64, s: &str) -> i64 { let mut v: Vec<i64> = Vec::new(); for k in 0..x { if k % $((i % 7 + 2)) == 0 { v.push(k * $i); } } println!(\"{} {}\", s, v.len()); let mut t = 0i64; for y in &v { t += *y; } t }"
    done
    echo "fn main() { let mut t = 0i64;"
    for i in $(seq 1 700); do echo "t += f$i(3, \"a\");"; done
    echo 'println!("{}", t); }'
} > "$WORK/long.cl"
C="$(new_cache)"
parts() {  # how many parts of it the C compiler is started for
    rm -f "$WORK/long"
    env "$1" CLACK_CACHE_DIR="$C" "$CLACK" build -v --release -o "$WORK/long" "$WORK/long.cl" > "$WORK/long.log" 2>&1 || fail "long program with $1: $(cat "$WORK/long.log")"
    grep -c 'part[0-9]*\.c ' "$WORK/long.log" || true
}
all="$(parts MACOSX_DEPLOYMENT_TARGET=14.0)"
[ "$all" -ge 2 ] || fail "the long program is compiled as one"
[ "$(parts MACOSX_DEPLOYMENT_TARGET=13.0)" = "$all" ] || fail "objects made for macOS 14 were taken for macOS 13"
echo "ok   objects of parts are kept apart by the environment of the C compiler"

# 21. Makefile install places clack-host beside clack and works end-to-end
INST="$WORK/install-prefix"
make -s -C "$ROOT" -o all install PREFIX="$INST"
INST="$(cd "$INST" && pwd -P)"
[ -x "$INST/bin/clack" ] && [ -x "$INST/bin/clack-host" ] || fail "make install did not install clack-host beside clack"
C="$(new_cache)"
out="$(CLACK_CACHE_DIR="$C" "$INST/bin/clack" -v -e 'println!("installed-ok");' 2>err)" \
    || fail "installed clack -e failed: $(cat err)"
[ "$out" = "installed-ok" ] || fail "installed output: $out"
grep -Fq "$INST/bin/clack-host" err || fail "installed clack did not use installed clack-host: $(cat err)"
echo "ok   make install places clack-host beside clack"

echo "fast_eval_host OK"
