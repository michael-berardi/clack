#!/usr/bin/env bash
# A generic function that calls itself with a new closure each time has no end of copies: that is an error, not a compiler that never stops.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-copies.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
cat > "$tmp/endless.cl" <<'P'
fn again(n: i32, work: impl FnOnce()) { if n > 0 { again(n - 1, move || work()); } }
fn main() { again(3, || println!("a")); }
P
cat > "$tmp/twice.cl" <<'P'
fn again(n: i32, work: impl Fn() + Copy) { if n > 0 { again(n - 1, move || work()); again(n - 1, move || { work(); work() }); } }
fn main() { again(3, || println!("a")); }
P
cat > "$tmp/fine.cl" <<'P'
fn again(n: i32, work: &dyn Fn()) { if n > 0 { again(n - 1, &|| work()); } else { work(); } }
fn main() { again(100, &|| println!("a")); }
P
for p in endless twice; do
  ( ulimit -t 60; "$clack" check "$tmp/$p.cl" > "$tmp/log" 2>&1 ); rc=$?
  if [ $rc = 1 ] && grep -q "CL3099.*a new type each time" "$tmp/log"; then echo "ok   $p"; else echo "FAIL $p: exit $rc, $(head -c 300 "$tmp/log")"; bad=1; fi
done
out=$("$clack" run "$tmp/fine.cl" 2>&1); if [ "$out" = a ]; then echo "ok   a type that stays the same"; else echo "FAIL $out"; bad=1; fi
exit $bad
