#!/usr/bin/env bash
# Patterns, labels and the rest of Rust's spelling: each program prints what its text file holds, with and without --release, and
# what is in a `_refused` folder is refused with the code its first line names.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-patterns.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
for name in patterns patterns_written patterns_long labels break_values chains references references_copied references_named references_kept; do
  for mode in "" --release; do
    "$clack" build $mode -o "$tmp/p" "$root/tests/trust/$name.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL $name $mode"; exit 1; }
    "$tmp/p" | diff "$root/tests/trust/$name.txt" - || { echo "FAIL $name $mode"; exit 1; }
  done
  echo "ok   $name"
done
(cd "$root/tests/trust/constant_patterns" && "$clack" run 2>&1) | diff "$root/tests/trust/constant_patterns/out.txt" - || { echo "FAIL constant_patterns"; exit 1; }
echo "ok   constant_patterns"
count=0
for f in "$root"/tests/trust/patterns_refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$clack" check "$f" > "$tmp/log" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not $want: $f"; exit 1; }
  count=$((count + 1))
done
echo "ok   $count programs that can miss a value or alias are refused"
# `s` is a part of `p` that has a name in a block: what it refers to is there after the block, too.
cat > "$tmp/copy.cl" <<'P'
struct P { a: i64, s: String }
fn main() { let p = P { a: 1, s: String::from("x") }; let q = P { a: 2, s: String::from("y") }; let g = if p.a > 5 { Some(&q.s) } else { let n = match &p { P { s, .. } => s }; Some(n) }; println!("{:?}", g); }
P
got=$("$clack" run "$tmp/copy.cl" 2>&1); [ "$got" = 'Some("x")' ] || { echo "$got"; echo "FAIL a reference that is given out of a block"; exit 1; }
echo "ok   a reference that is given out of a block"
