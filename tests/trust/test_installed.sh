#!/usr/bin/env bash
# `make install` brings everything a program can take: what is installed builds one that uses every file of the runtime.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-installed.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
make -s -o all install PREFIX="$tmp/to" > /dev/null
cp tests/trust/installed.cl "$tmp/"; cd "$tmp"
for how in "" --release; do
  [ "$(env -u CLACK_ROOT_DIR CLACK_CACHE_DIR="$tmp/cache" "$tmp/to/bin/clack" run $how installed.cl)" = "all of it" ] || { echo "FAIL installed $how"; exit 1; }
done
echo "ok   an installed compiler has every file it needs"
