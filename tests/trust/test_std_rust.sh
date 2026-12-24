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
    diff "$WORK/out" "$want" || { echo "FAIL $name $mode"; exit 1; }
  done
done
# A program that uses none of it does not carry it.
printf 'fn main() { println!("hello"); }\n' > "$WORK/one.cl"
"$CLACK" build --release -o "$WORK/one" "$WORK/one.cl"
if nm "$WORK/one" 2> /dev/null | grep -q clack_std_; then echo "FAIL a program of one line has the standard library in it"; exit 1; fi
echo "ok   $(ls "$DIR"/*.cl | wc -l | tr -d ' ') programs print what they print in Rust"
