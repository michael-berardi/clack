#!/usr/bin/env bash
# A file that is not there is named, and nothing else happens.
set -uo pipefail
clack="${CLACK:-${1:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}}"
for how in run check build check; do
  out=$("$clack" $how /nowhere/no.cl 2>&1); rc=$?
  [ $rc = 1 ] && [ "$out" = "clack: cannot read source: /nowhere/no.cl" ] || { echo "FAIL $how: $rc $out"; exit 1; }
done
echo "ok   a file that is not there"
