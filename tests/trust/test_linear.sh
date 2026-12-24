#!/usr/bin/env bash
# A #[linear] value is used exactly once, also where its type is only inferred: linear.cl runs, and each line below is refused.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-linear.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
"$clack" build -o "$tmp/a" "$root/tests/trust/linear.cl" > "$tmp/log" 2>&1 || { echo "FAIL linear.cl"; cat "$tmp/log"; exit 1; }
"$tmp/a" > "$tmp/out" && diff "$root/tests/trust/linear.txt" "$tmp/out" && echo "ok   each value used once"
for how in "" "--release"; do
  "$clack" build $how -o "$tmp/a" "$root/tests/trust/linear_patterns.cl" > "$tmp/log" 2>&1 || { echo "FAIL linear_patterns.cl $how"; cat "$tmp/log"; exit 1; }
  "$tmp/a" > "$tmp/out" && diff "$root/tests/trust/linear_patterns.txt" "$tmp/out" && echo "ok   the same through patterns, labels and closures $how"
done
cat > "$tmp/head.cl" <<'CL'
#[linear] struct S { h: i64 }
struct W { s: S, n: i64 }
struct Two { a: S, b: S }
enum E { Has(S), Both { a: S, b: S }, No, Never }
struct Opt { s: Option<S> }
fn w() -> W { W { s: one(), n: 1 } }
fn two() -> Two { Two { a: one(), b: one() } }
fn one() -> S { S { h: 1 } }
fn mk() -> Result<S, String> { Ok(one()) }
fn close(s: S) { drop(s); }
fn list() -> Vec<S> { vec![one()] }
fn main() {}
CL
bad=0
refuse() {  # what, the code, a function
  { cat "$tmp/head.cl"; echo "$3"; } > "$tmp/r.cl"
  if "$clack" check --json "$tmp/r.cl" > "$tmp/log" 2>&1 || ! grep -q "\"$2\"" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; bad=1; fi
}
refuse "from ?" CL4001 'fn f() -> Result<(), String> { let t = mk()?; Ok(()) }'
refuse "from a call" CL4001 'fn f() { let t = mk(); }'
refuse "a call as a statement" CL4001 'fn f() { mk(); }'
refuse "thrown into _" CL4001 'fn f() { let _ = mk(); }'
refuse "bound in a match" CL4001 'fn f() { match mk() { Ok(t) => {}, Err(e) => {} } }'
refuse "left out of a match" CL4001 'fn f() { match mk() { Ok(_) => {}, Err(e) => {} } }'
refuse "a match of anything" CL4001 'fn f() { match mk() { _ => {} } }'
refuse "the rest of a match" CL4001 'fn f() { let o = Some(one()); match o { None => {}, _ => {} } }'
refuse "bound in if let" CL4001 'fn f() { if let Ok(t) = mk() { } }'
refuse "in a tuple" CL4001 'fn f() { let p = (one(), 1); }'
refuse "half a tuple" CL4001 'fn f() { let (a, b) = (one(), one()); close(a); }'
refuse "in a field" CL4001 'fn f() { let w = W { s: one(), n: 1 }; let n = w.n; }'
refuse "one of two fields" CL4001 'fn f() { let w = Two { a: one(), b: one() }; close(w.a); }'
refuse "a field on one path" CL4001 'fn f(c: bool) { let w = W { s: one(), n: 1 }; if c { close(w.s); } }'
refuse "a field twice" CL4003 'fn f() { let w = W { s: one(), n: 1 }; close(w.s); close(w.s); }'
refuse "a field written over" CL4001 'fn f() { let mut w = W { s: one(), n: 1 }; w.s = one(); drop(w); }'
refuse "a parameter that holds one" CL4001 'fn f(w: W) { println!("{}", w.n); }'
refuse "in an enum" CL4001 'fn f() { let e = E::Has(one()); match e { E::No => {}, _ => {} } }'
refuse "the elements of a loop" CL4001 'fn f() { let v = vec![one()]; for x in v { println!("{}", x.h); } }'
refuse "a list from a call" CL4001 'fn f() { for x in list() { } }'
refuse "a loop left by break" CL4001 'fn f() { for x in list() { close(x); break; } }'
refuse "a loop left by return" CL4001 'fn f() { for x in list() { close(x); return; } }'
refuse "a list gone through twice" CL4002 'fn f() { let v = list(); for x in v { close(x); } for y in v { close(y); } }'
refuse "an element of a shared list" CL3008 'fn f() { let v = list(); for x in &v { drop(x); close(*x); } drop(v); }'
refuse "a list filled later" CL4001 'fn f() { let mut v = Vec::new(); v.push(one()); }'
refuse "out of an element" CL3008 'fn f() { let v = list(); let a = v[0]; close(a); drop(v); }'
refuse "out of a reference" CL3008 'fn f(w: &W) { close(w.s); }'
refuse "cloned" CL4002 'fn f() { let v = list(); let u = v.clone(); drop(u); drop(v); }'
refuse "repeated" CL4002 'fn f() { let v = vec![one(); 3]; drop(v); }'
refuse "cleared away" CL4001 'fn f() { let mut v = list(); v.clear(); drop(v); }'
refuse "unwrapped twice" CL4002 'fn f() { let o = Some(one()); close(o.unwrap()); close(o.unwrap()); }'
refuse "unwrapped and left" CL4001 'fn f() { let s = mk().unwrap(); }'
refuse "a branch that gives it" CL4001 'fn f(c: bool) { let x = if c { one() } else { one() }; }'
refuse "skipped in a round" CL4001 'fn f() { let mut i = 0; while i < 2 { let s = one(); if i > 0 { close(s); } i += 1; } }'
count=0
while IFS= read -r line; do  # the code, what it is, a function
  what=${line#* }; refuse "${what%% | *}" "${line%% *}" "${line#* | }"; count=$((count + 1))
done < "$root/tests/trust/linear_refused.txt"
echo "ok   $count more ways, through patterns, labels, let-else, chains and closures"
[ "$bad" = 0 ] && echo "ok   each way of losing or doubling one is refused"
