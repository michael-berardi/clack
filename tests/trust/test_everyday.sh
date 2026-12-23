#!/usr/bin/env bash
# What everyday programs use: everyday.cl prints the same with and without --release, linked by Clack itself and by the system.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-everyday.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
same() {  # what, options and environment of the build
  local what=$1; shift
  env "$@" "$root/tests/trust/everyday.cl" > "$tmp/log" 2>&1 || { echo "FAIL $what"; cat "$tmp/log"; exit 1; }
  "$tmp/a" > "$tmp/out" && diff "$root/tests/trust/everyday.txt" "$tmp/out" && echo "ok   $what"
}
same "as written" "$clack" build --no-cache -o "$tmp/a"
same "with --release" "$clack" build --no-cache --release -o "$tmp/a"
same "with --release and the system's linker" CLACK_LINKER=system "$clack" build --no-cache --release -o "$tmp/a"
printf '#!/bin/sh\nexec cc "$@"\n' > "$tmp/another-cc"; chmod +x "$tmp/another-cc"
same "with --release and another C compiler's name" CC="$tmp/another-cc" "$clack" build --no-cache --release -o "$tmp/a"
