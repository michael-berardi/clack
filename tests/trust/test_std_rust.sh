#!/usr/bin/env bash
# Rust's standard library under its own names. Every program in `std_rust` is a Rust program too, and the text files hold what rustc's
# build of it prints. With a rustc at hand, `RECORD=1` writes them anew.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=${CLACK:-$PWD/build/clack}; DIR=$PWD/tests/trust/std_rust; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
for f in "$DIR"/*.cl; do
  want=${f%.cl}.txt; name=$(basename "$f" .cl)
  if [ -n "${RECORD:-}" ]; then
    cp "$f" "$WORK/$name.rs"; rustc --edition 2021 -A warnings -o "$WORK/r" "$WORK/$name.rs"
    "$WORK/r" > "$want" 2> /dev/null || true
  fi
  for mode in "" --release; do
    "$CLACK" build $mode -o "$WORK/p" "$f" > "$WORK/log" 2>&1 || { head -20 "$WORK/log"; echo "FAIL $name $mode does not build"; exit 1; }
    "$WORK/p" > "$WORK/out" 2> /dev/null || true
    sed 's/(os error 111)/(os error 61)/; s/{ code: 111,/{ code: 61,/' "$WORK/out" > "$WORK/said"  # what Linux calls a refused connection
    diff "$WORK/said" "$want" || { echo "FAIL $name $mode"; exit 1; }
  done
done
# Cases that must panic as in Rust (one binary, chosen by argument).
cat > "$WORK/panics.cl" << 'PANIC_EOF'
use std::collections::{BTreeMap, BTreeSet};
use std::ops::Bound;
use std::path::{Path, PathBuf};
use std::time::Duration;
fn main() {
    let which = std::env::args().nth(1).unwrap_or_default();
    let v = vec![1, 2, 3];
    if which == "windows0" { let _ = v.windows(0); }
    else if which == "chunks0" { let _ = v.chunks(0); }
    else if which == "chunks_exact0" { let _ = v.chunks_exact(0); }
    else if which == "rchunks0" { let _ = v.rchunks(0); }
    else if which == "path_with_slash" { let _ = Path::new("foo.txt").with_extension("a/b"); }
    else if which == "path_set_slash" { let mut p = PathBuf::from("/"); let _ = p.set_extension("a/b"); }
    else if which == "dur_inf" { let _ = Duration::from_secs_f64(f64::INFINITY); }
    else if which == "dur_big" { let _ = Duration::from_secs_f64(1e30); }
    else if which == "dur_nan" { let _ = Duration::from_secs_f32(f32::NAN); }
    else if which == "bt_inv" { let mut m = BTreeMap::new(); m.insert(1, 1); m.insert(10, 10); let _ = m.range(5..3).collect::<Vec<_>>(); }
    else if which == "bts_inv" { let mut s = BTreeSet::new(); s.insert(1); s.insert(10); let _ = s.range(5..3).collect::<Vec<_>>(); }
    else if which == "bt_ee" { let mut m = BTreeMap::new(); m.insert(10, 1); let _ = m.range((Bound::Excluded(10), Bound::Excluded(10))).collect::<Vec<_>>(); }
    else if which == "isqrt_neg" { let _ = (-4i32).isqrt(); }
    else if which == "radix1" { let _ = i32::from_str_radix("10", 1); }
    else if which == "radix37" { let _ = i32::from_str_radix("10", 37); }
}
PANIC_EOF
"$CLACK" build -o "$WORK/panics" "$WORK/panics.cl" > "$WORK/log" 2>&1 || { head -20 "$WORK/log"; echo "FAIL panics does not build"; exit 1; }
for c in windows0 chunks0 chunks_exact0 rchunks0 path_with_slash path_set_slash dur_inf dur_big dur_nan bt_inv bts_inv bt_ee isqrt_neg radix1 radix37; do
  if ( "$WORK/panics" "$c" ) > /dev/null 2>&1; then echo "FAIL panic expected for $c"; exit 1; fi
done
# A program that uses none of it does not carry it.
printf 'fn main() { println!("hello"); }\n' > "$WORK/one.cl"
"$CLACK" build --release -o "$WORK/one" "$WORK/one.cl"
if nm "$WORK/one" 2> /dev/null | grep -q clack_std_; then echo "FAIL a program of one line has the standard library in it"; exit 1; fi
echo "ok   $(ls "$DIR"/*.cl | wc -l | tr -d ' ') programs print what they print in Rust"
