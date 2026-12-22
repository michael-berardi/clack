#!/usr/bin/env bash
# A loop over `&mut v`, a match on `&mut o`, a `&mut` in a literal or in a variable works on the thing itself, never on a copy.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-places.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
"$clack" build -o "$tmp/places" "$root/tests/trust/places.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
"$tmp/places" > "$tmp/got"
diff "$root/tests/trust/places.txt" "$tmp/got" && echo "ok   $(wc -l < "$tmp/got" | tr -d ' ') lines as from rustc"
CLACK_CACHE_DIR="$tmp/cache" "$clack" build --release --no-cache -o "$tmp/release" "$root/tests/trust/places.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
"$tmp/release" | diff "$root/tests/trust/places.txt" - && echo "ok   and with --release"
# What a loop over `&mut v` hands out points into v: v cannot be changed while that is still used.
refused() {
  printf 'fn main() { %s }\n' "$2" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1 || ! grep -q 'CL400[345]' "$tmp/log"; then echo "FAIL $1"; exit 1; else echo "ok   $1"; fi
}
refused "an element kept from the loop, then a change" 'let mut v = vec![String::from("a")]; let mut o = String::new(); let mut last = &mut o; for x in &mut v { last = x; } v.clear(); println!("{}", last);'
refused "the same through iter_mut" 'let mut v = vec![String::from("a")]; let mut o = String::new(); let mut last = &mut o; for x in v.iter_mut() { last = x; } v.clear(); println!("{}", last);'
refused "the same through a variable" 'let mut v = vec![String::from("a")]; let u = &mut v; let mut o = String::new(); let mut last = &mut o; for x in u { last = x; } u.clear(); println!("{}", last);'
refused "a change inside the loop" 'let mut v = vec![String::from("a")]; for x in &mut v { v.push(String::from("b")); x.push_str("c"); }'
refused "a change inside the loop over iter_mut" 'let mut v = vec![String::from("a")]; for x in v.iter_mut() { v.push(String::from("b")); x.push_str("c"); }'
refused "a part kept from a match, then a change" 'let mut a = Some(String::from("a")); let mut o = String::new(); let mut r = &mut o; match &mut a { Some(x) => { r = x; }, None => {} } a = None; println!("{}", r);'
refused "a part of a variable matched, then a change" 'let mut a = Some(String::from("a")); let u = &mut a; match u { Some(x) => { *u = None; x.push_str("b"); }, None => {} }'
