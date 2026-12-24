#!/usr/bin/env bash
# Closures, iterator chains and functions that take a closure mean the same as in Rust: the text files hold what rustc's build of these
# programs prints (with `Map` as BTreeMap). What is in `refused` is refused by rustc too, or cannot be done here, for the reason in its first line.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=$PWD/build/clack; DIR=$PWD/tests/trust/closures; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
for f in "$DIR"/*.cl; do
  for mode in "" --release; do
    "$CLACK" build $mode -o "$WORK/p" "$f"
    "$WORK/p" > "$WORK/out" 2> "$WORK/err" || { cat "$WORK/err"; echo "FAIL $f $mode"; exit 1; }
    diff "$WORK/out" "${f%.cl}.txt" || { echo "FAIL $f $mode"; exit 1; }
  done
  echo "ok   $(basename "$f" .cl)"
done
for f in "$DIR"/refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$CLACK" build -o "$WORK/p" "$f" > "$WORK/out" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$WORK/out" || { cat "$WORK/out"; echo "FAIL not $want: $f"; exit 1; }
  if grep -q "[a-z]'[0-9]" "$WORK/out"; then cat "$WORK/out"; echo "FAIL a made name is shown: $f"; exit 1; fi
done
echo "ok   what rustc refuses is refused"
