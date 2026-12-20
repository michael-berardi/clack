#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat >"$tmp/new.cl" <<'CL'
fn identity(x: i64) -> i64
    requires { x.new == x }
{ x }
fn main() {}
CL
if "$clack" check "$tmp/new.cl" >"$tmp/log" 2>&1; then
    echo 'unexpected success: .new in requires' >&2
    exit 1
fi
grep -Fq 'error[CL5002]' "$tmp/log" || { cat "$tmp/log" >&2; exit 1; }
