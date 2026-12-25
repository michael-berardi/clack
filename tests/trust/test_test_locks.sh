#!/bin/sh
# Tests run in processes of their own, side by side: a lock in a `static` that holds nothing still lets one at a time.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache" TMPDIR="$work"
for i in 1 2 3; do
    "${CLACK:-$root/build/clack}" test --no-cache "$root/tests/trust/test_locks.cl" -- --cases 5 --test-threads 13 > "$work/out" 2>&1 || { cat "$work/out"; exit 1; }
    grep -q '^13 passed; 0 failed$' "$work/out" || { cat "$work/out"; exit 1; }
done
echo "PASS locks between tests"
