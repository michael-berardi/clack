#!/usr/bin/env bash
# `clack lsp`: every feature of the language server, through its pipes; and no broken program, nor a compiler that stops, ends it.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-lsp.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
python3 "$root/tests/trust/lsp/features.py" "$clack" "$tmp" || bad=1
# LSP_BROKEN=0 is every source file of the repository, cut and broken in many places
python3 "$root/tests/trust/lsp/broken.py" "$clack" "$root" "$tmp" "${LSP_BROKEN:-60}" || bad=1
exit $bad
