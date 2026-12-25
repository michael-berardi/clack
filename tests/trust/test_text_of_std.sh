#!/usr/bin/env bash
# text_of_std.cl: methods that are written in Clack on what a command or a Json gives.
# Then a program that prints less than fits into its buffer, to a pipe that nobody reads: it ends by SIGPIPE, not with 0; a closed stdout is no error, as in Rust.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-text-of-std.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
echo 'fn main() { println!("hi"); }' > "$tmp/p.cl"
echo 'fn main() { println!("hi"); std::process::exit(0); }' > "$tmp/x.cl"
for how in "" "--release"; do
  "$clack" build $how -o "$tmp/a" "$root/tests/trust/text_of_std.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
  "$tmp/a" | diff "$root/tests/trust/text_of_std.txt" - && echo "ok   text_of_std.cl $how"
  for name in p x; do
    "$clack" build $how -o "$tmp/$name" "$tmp/$name.cl" > /dev/null
    python3 - "$tmp/$name" <<'PY'
import os, signal, subprocess, sys
r, w = os.pipe(); os.close(r)
got = subprocess.run([sys.argv[1]], stdout=w, stderr=subprocess.PIPE).returncode
assert got == -signal.SIGPIPE, f'nobody reads: {got}'
assert subprocess.run([sys.argv[1]], stdout=subprocess.PIPE).stdout == b'hi\n'
PY
    "$tmp/$name" >&-
  done
  echo "ok   a pipe that nobody reads $how"
done
