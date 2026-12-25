#!/usr/bin/env bash
# `clack bench`: numbers with a confidence, a comparison with a kept program, whole programs in turns.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-$root/build/clack}"
W=$(mktemp -d "${TMPDIR:-/tmp}/clack-bench.XXXXXX"); trap 'rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache"
fail() { echo "FAIL bench: $*" >&2; exit 1; }
cd "$W"
has() { case "$out" in *"$1"*) ;; *) fail "expected '$1' in: $out";; esac; }
write() { cat > b.cl <<E
use std::hint::black_box;
fn work(n: u64) -> u64 { let mut s = 0u64; for i in 0..black_box(n) { s = s.wrapping_add(i * i ^ s); } s }
fn main() { println!("{}", work(20000000)); }
#[bench] fn work_some() -> u64 { work($1) }
#[bench] fn text() -> String { let mut s = String::new(); for _ in 0..black_box(50) { s.push_str("some words"); } s }
E
}
write 1000
out="$("$clack" bench b.cl)"; has 'work_some  median '; has '% confidence)'; has 'no allocations'; has ' of '; has 'text'
out="$("$clack" bench b.cl -- work)"; has 'work_some'; case "$out" in *text*) fail "another one ran: $out";; esac
"$clack" bench b.cl --json -- work_some --exact | python3 -c '
import json, sys
d = json.load(sys.stdin); b = d["benchmarks"]; assert len(b) == 1, d
b = b[0]; assert b["name"] == "work_some" and 0 < b["low_ns"] <= b["median_ns"] <= b["high_ns"] and b["samples"] > 50 and b["allocations"] == 0, b'
"$clack" bench b.cl --save base -- text | grep 'kept as base' > /dev/null || fail 'save'
out="$("$clack" bench b.cl --compare base --fail-on-regression)" || fail "the same program: $out"; has 'byte for byte'
write 2000; if out="$("$clack" bench b.cl --compare base --fail-on-regression -- work_some 2>&1)"; then fail "twice the work is no regression: $out"; fi; has 'slower than base'
write 400; out="$("$clack" bench b.cl --compare base --fail-on-regression -- work_some 2>&1)" || fail "less work: $out"; has 'faster'
if out="$("$clack" bench b.cl --compare none 2>&1)"; then fail 'compares with nothing'; fi; has 'there is no kept program none'
if out="$("$clack" bench b.cl --save ../out 2>&1)"; then fail 'a name that is a path'; fi; [ ! -e out ] || fail 'wrote elsewhere'
if out="$("$clack" bench b.cl --fail-on-regression 2>&1)"; then fail 'nothing to compare'; fi
if [ "${OS:-}" != Windows_NT ]; then
    sed 's/20000000/90000000/' b.cl > slow.cl; "$clack" build --release -o slow slow.cl; "$clack" build --release -o same b.cl
    out="$("$clack" bench b.cl --against ./slow --fail-on-regression)" || fail "$out"; has 'faster'; has 'they do NOT print the same'; has 'cpu '; has 'memory '
    out="$("$clack" bench b.cl --against "'./same'")" || fail "$out"; has 'both print the same'
    if out="$("$clack" bench slow.cl --against ./same --fail-on-regression 2>&1)"; then fail "not slower: $out"; fi; has 'slower'
    if out="$("$clack" bench b.cl --against false 2>&1)"; then fail 'a command that fails'; fi; has 'false ended with status 1'
fi
printf '#[bench] fn stops() { panic!("no"); }\nfn main() {}\n' > p.cl
if out="$("$clack" bench p.cl 2>&1)"; then fail 'a benchmark that panics'; fi; has 'panic: no'
echo 'bench ok'
