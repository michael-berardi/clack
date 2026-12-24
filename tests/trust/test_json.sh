#!/usr/bin/env bash
# Typed JSON. The text files hold what these same files print when cargo builds them with serde and serde_json: every program here is
# valid Rust. What is in `refused` must not build, with the code that its first line names.
#   CARGO=1 tests/trust/test_json.sh   writes the text files again (needs cargo, serde with `derive`, and serde_json)
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
dir=$root/tests/trust/json
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-json.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
if [ -n "${CARGO:-}" ]; then
  mkdir -p "$tmp/rust/src"
  printf '[package]\nname = "json"\nversion = "0.0.0"\nedition = "2021"\n[dependencies]\nserde = { version = "1", features = ["derive"] }\nserde_json = "1"\n' > "$tmp/rust/Cargo.toml"
  for f in "$dir"/*.rs; do cp "$f" "$tmp/rust/src/main.rs"; (cd "$tmp/rust" && cargo run -q 2>/dev/null) > "${f%.rs}.txt"; done
fi
for f in "$dir"/*.rs; do
  name=$(basename "$f" .rs)
  for mode in "" --release; do
    "$clack" build $mode -o "$tmp/p" "$f" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL $name $mode"; exit 1; }
    "$tmp/p" | diff "$dir/$name.txt" - || { echo "FAIL $name $mode"; exit 1; }
  done
  # Reading and writing gives everything back, also where the text is wrong halfway. (With --release, `main` leaves that to the system.)
  if command -v leaks > /dev/null; then
    "$clack" build -o "$tmp/p" "$f" > "$tmp/log" 2>&1
    leaks --atExit -- "$tmp/p" > "$tmp/leaks" 2>&1 || true
    grep -q " 0 leaks for 0 total leaked bytes" "$tmp/leaks" || { grep 'leaks for' "$tmp/leaks"; echo "FAIL $name leaks"; exit 1; }
  fi
  echo "ok   $name"
done
count=0
for f in "$dir"/refused/*.rs; do
  want=$(head -1 "$f" | cut -c4-)
  if "$clack" build -o "$tmp/p" "$f" > "$tmp/log" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not $want: $f"; exit 1; }
  count=$((count + 1))
done
echo "ok   $count programs that JSON has no answer for are refused"
