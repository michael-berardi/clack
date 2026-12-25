#!/usr/bin/env bash
# `as_deref` of an `Option<Vec<T>>` gives a part of a list, as in Rust. as_deref_lists.cl runs built both ways and prints what rustc's program does (.txt);
# where a `&Vec<T>` is kept, a part of a list is refused: what would be made for it is gone before it is looked at.
# arms_part_of_list.cl: one arm of an `if` or `match` gives a part and another a whole list, and the whole is a part, as in Rust.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-as-deref.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
for name in as_deref_lists arms_part_of_list; do for how in "" "--release"; do
  "$clack" build $how -o "$tmp/a" "$root/tests/trust/$name.cl" > "$tmp/log" 2>&1 || { echo "FAIL $name.cl $how"; cat "$tmp/log"; exit 1; }
  "$tmp/a" > "$tmp/out" 2> /dev/null && diff "$root/tests/trust/$name.txt" "$tmp/out" && echo "ok   $name.cl $how"
done; done
echo 'fn f(o: Option<&Vec<u8>>, s: Option<&[u8]>) -> usize { o.or(s).unwrap().len() } fn main() { f(None, None); }' > "$tmp/r.cl"
echo 'fn f(c: bool, r: &Vec<u8>, s: &[u8]) -> usize { let h: &Vec<u8> = match c { true => r, false => &s[1..] }; h.len() } fn main() { f(true, &vec![1], &[1]); }' > "$tmp/s.cl"
for r in r s; do
  if "$clack" build -o "$tmp/a" "$tmp/$r.cl" > "$tmp/log" 2>&1; then echo "FAIL a part of a list where a whole one is kept ($r)"; exit 1; fi
  grep -q 'this is a part of a list' "$tmp/log" || { cat "$tmp/log"; exit 1; }
done
echo "ok   refused"
