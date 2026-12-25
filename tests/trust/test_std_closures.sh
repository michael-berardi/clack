#!/usr/bin/env bash
# Closures, iterator chains, generics and `dyn` together with Rust's standard library. Every program in `std_closures` is a Rust program
# too, and the text files hold what rustc's build of it prints. With a rustc at hand, `RECORD=1` writes them anew. What is in `refused`
# must not build, with the code that its first line names.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=${CLACK:-$PWD/build/clack}; DIR=$PWD/tests/trust/std_closures; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
for f in "$DIR"/*.cl; do
  want=${f%.cl}.txt; name=$(basename "$f" .cl)
  if [ -n "${RECORD:-}" ]; then
    cp "$f" "$WORK/$name.rs"; rustc --edition 2021 -A warnings -o "$WORK/r" "$WORK/$name.rs"; "$WORK/r" > "$want"
  fi
  for mode in "" --release; do
    "$CLACK" build $mode -o "$WORK/p" "$f" > "$WORK/log" 2>&1 || { head -20 "$WORK/log"; echo "FAIL $name $mode does not build"; exit 1; }
    "$WORK/p" > "$WORK/out" || { echo "FAIL $name $mode stops"; exit 1; }
    diff "$WORK/out" "$want" || { echo "FAIL $name $mode"; exit 1; }
  done
done
echo "ok   $(ls "$DIR"/*.cl | wc -l | tr -d ' ') programs print what they print in Rust"
for f in "$DIR"/refused/*.cl; do
  want=$(head -1 "$f" | cut -d' ' -f2)
  if "$CLACK" build -o "$WORK/p" "$f" > "$WORK/log" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$WORK/log" || { cat "$WORK/log"; echo "FAIL not $want: $f"; exit 1; }
done
echo "ok   what is not there yet is refused"
