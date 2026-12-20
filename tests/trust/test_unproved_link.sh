#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cas"

# Use independent builds so one earlier error cannot mask a missing check.
reject() {
    local code=$1 body=$2
    shift 2
    printf '%s\nfn main() {}\n' "$body" >"$tmp/$code.cl"
    if "$clack" build "$@" "$tmp/$code.cl" -o "$tmp/out" --emit-evidence "$tmp/report.json" >"$tmp/log" 2>&1; then
        echo "unexpected success: $code ($body)" >&2
        return 1
    fi
    grep -Fq "error[$code]" "$tmp/log" || { cat "$tmp/log" >&2; return 1; }
    [[ ! -e "$tmp/out" && ! -e "$tmp/report.json" ]]
}
reject CL5003 'extern "C" fn foreign(x: i64) -> i64;'
reject CL5010 'fn unknown(x: i64) -> i64 ensures { result > 0 } { x }' --strict
reject CL5011 '#[never_panics] fn divide() -> i64 { 4 / 0 }'
reject CL4005 'fn dangling() -> &i64 { let x = 4; &x }'
reject CL3008 'fn write(x: &i64) { *x = 1; }'
