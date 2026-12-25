#!/usr/bin/env bash
# What ports of Rust programs ran into. Each program prints what rustc's build of it prints, with and without --release, with the memory
# checker of the C compiler where there is one, and also after `clack fmt`. What is in `refused` is refused: the first line names the code.
# A folder in `projects` is a project (`app`, or the folder itself) with the packages it uses, and what it prints.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"; dir=$root/tests/trust/gaps
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-gaps.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}"  # Box::leak and a panic leave memory; Linux would count it
export CLACK_CACHE_DIR="$tmp/cache"
printf '#!/bin/sh\nexec cc -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer "$@"\n' > "$tmp/checked"; chmod +x "$tmp/checked"
echo 'int main(void) { return 0; }' > "$tmp/a.c"; checks=0
if "$tmp/checked" -o "$tmp/a" "$tmp/a.c" 2> /dev/null && "$tmp/a" 2> /dev/null; then checks=1; fi
one() {  # program, output, words for the message, the rest for clack; `tmp` is a folder of its own
  "$clack" build "${@:4}" -o "$tmp/p" "$1" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL $3"; exit 1; }
  "$tmp/p" > "$tmp/out" 2> "$tmp/err" || { head -20 "$tmp/err"; echo "FAIL $3: stopped"; exit 1; }
  diff "$2" "$tmp/out" || { echo "FAIL $3"; exit 1; }
}
three() { one "$1" "$2" "$3"; one "$1" "$2" "$3 --release" --release; if [ $checks = 1 ]; then CC="$checked" one "$1" "$2" "$3, memory"; fi; }
program() {
  local f=$1 name; name=$(basename "$f" .cl)
  three "$f" "$dir/$name.txt" "$name"
  cp "$f" "$tmp/f.cl"; "$clack" fmt "$tmp/f.cl" > /dev/null; one "$tmp/f.cl" "$dir/$name.txt" "$name after clack fmt"
}
project() {
  local at=$tmp/project; cp -R "$1" "$at"; if [ -d "$at/app" ]; then at=$at/app; fi
  three "$at" "$1/output.txt" "$(basename "$1")"
}
checked=$tmp/checked; top=$tmp; count=0; jobs=()
bad=0  # all are waited for, also when one failed: the others still use the cache that goes at the end
finish() { for j in ${jobs[@]+"${jobs[@]}"}; do wait "$j" || bad=1; done; jobs=(); }
start() { count=$((count + 1)); mkdir "$top/$count"; ( trap - EXIT; tmp=$top/$count; "$@" ) & jobs+=($!); if [ ${#jobs[@]} = 6 ]; then finish; fi; }
for f in "$dir"/*.cl; do if [ -f "$f" ]; then start program "$f"; fi; done
for f in "$dir"/projects/*/; do start project "${f%/}"; done
finish
[ $bad = 0 ] || exit 1
echo "ok   $count programs print what they print in Rust"
count=0
for f in "$dir"/refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$clack" build -o "$tmp/refused" "$f" > "$tmp/log" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not $want: $f"; exit 1; }
  count=$((count + 1))
done
echo "ok   $count programs that Rust refuses are refused"
