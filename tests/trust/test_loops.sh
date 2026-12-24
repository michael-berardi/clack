#!/usr/bin/env bash
# The type of a loop: loops.cl runs, also with --release, and each line below is refused.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-loops.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
for how in "" "--release"; do
  "$clack" build $how -o "$tmp/a" "$root/tests/trust/loops.cl" > "$tmp/log" 2>&1 || { echo "FAIL loops.cl $how"; cat "$tmp/log"; exit 1; }
  "$tmp/a" > "$tmp/out" && diff "$root/tests/trust/loops.txt" "$tmp/out" && echo "ok   loops.cl $how"
done
bad=0
refuse() {  # what, the code, a program
  echo "$3 fn main() {}" > "$tmp/r.cl"
  if "$clack" check --json "$tmp/r.cl" > "$tmp/log" 2>&1 || ! grep -q "\"$2\"" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; bad=1; fi
}
refuse "a loop with break is no i64" CL3003 'fn f(c: bool) -> i64 { loop { if c { break; } } }'
refuse "two kinds of value" CL3003 'fn f() -> i64 { loop { break 1; break "a"; } }'
refuse "a value of another type" CL3003 'fn f() -> String { loop { break 1; } }'
refuse "a value out of while" CL3003 'fn f() { while true { break 1; } }'
refuse "a linear value from a loop" CL4001 '#[linear] struct S { h: i64 } fn f() { let s = loop { break S { h: 1 }; }; }'
[ "$bad" = 0 ] && echo "ok   refused"
