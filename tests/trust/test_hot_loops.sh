#!/usr/bin/env bash
# Loops over lists: built both ways hot_loops.cl does what Rust does (the .txt is what rustc's program prints), and so does loops_that_stop.cl:
# (loops_other_names.cl: lists that a `&mut` from before the loop changes, too)
# loops that end in a panic which is caught, with more rounds than a usize can count, or that change what they go over in their first line.
# Then programs of random loops: with --release they do what they do without it, and what Rust does where rustc is there. HOT_LOOPS=n for n of them.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-hot-loops.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
for name in hot_loops loops_that_stop loops_other_names; do for how in "" "--release"; do
  "$clack" build $how -o "$tmp/a" "$root/tests/trust/$name.cl" > "$tmp/log" 2>&1 || { echo "FAIL $name.cl $how"; cat "$tmp/log"; exit 1; }
  "$tmp/a" > "$tmp/out" 2> /dev/null && diff "$root/tests/trust/$name.txt" "$tmp/out" && echo "ok   $name.cl $how"
done; done
seed=${HOT_LOOPS_SEED:-0}; count=${HOT_LOOPS:-12}
for ((i = seed; i < seed + count; i++)); do
  python3 "$root/tests/trust/gen_hot_loops.py" "$i" 12 > "$tmp/p.cl"
  if command -v rustc > /dev/null; then cp "$tmp/p.cl" "$tmp/p.rs"; rustc -Awarnings -O -C overflow-checks=on -o "$tmp/want" "$tmp/p.rs"
  else "$clack" build -o "$tmp/want" "$tmp/p.cl" > /dev/null; fi
  "$clack" build --release -o "$tmp/got" "$tmp/p.cl" > /dev/null
  "$tmp/want" > "$tmp/want.txt" 2> /dev/null; "$tmp/got" > "$tmp/got.txt" 2> /dev/null
  cmp -s "$tmp/want.txt" "$tmp/got.txt" || { echo "FAIL random loops, seed $i"; diff "$tmp/want.txt" "$tmp/got.txt" | head -5; exit 1; }
done
echo "ok   $count programs of random loops"
command -v rustc > /dev/null || exit 0  # it says which of these are programs at all
same=0
for ((i = seed; i < seed + 2 * count; i++)); do
  python3 "$root/tests/trust/gen_loop_names.py" "$i" > "$tmp/p.cl"; cp "$tmp/p.cl" "$tmp/p.rs"
  rustc -Awarnings -O -C overflow-checks=on -o "$tmp/want" "$tmp/p.rs" 2> /dev/null || continue
  "$clack" build --release -o "$tmp/got" "$tmp/p.cl" > "$tmp/log" 2>&1 || { echo "FAIL loops with other names, seed $i"; head -5 "$tmp/log"; exit 1; }
  "$tmp/want" > "$tmp/want.txt" 2> /dev/null; "$tmp/got" > "$tmp/got.txt" 2> /dev/null
  cmp -s "$tmp/want.txt" "$tmp/got.txt" || { echo "FAIL loops with other names, seed $i"; diff "$tmp/want.txt" "$tmp/got.txt" | head -5; exit 1; }
  same=$((same + 1))
done
[ $same -gt 0 ] || { echo "FAIL rustc took none of the loops with other names"; exit 1; }
echo "ok   $same programs whose lists have other names"
