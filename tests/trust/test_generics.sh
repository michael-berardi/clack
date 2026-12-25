#!/usr/bin/env bash
# Type parameters and traits: each program prints what rustc's build of it prints (the text files hold that), with and without --release,
# with the memory checker of the C compiler where there is one, and also after `clack fmt`. What is in `refused` rustc refuses, too; the
# first line names the code. A promise of a generic function is proved for each type it is used with.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"; dir=$root/tests/trust/generics
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-generics.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
printf '#!/bin/sh\nexec cc -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer "$@"\n' > "$tmp/checked"; chmod +x "$tmp/checked"
echo 'int main(void) { return 0; }' > "$tmp/a.c"; checks=0
if "$tmp/checked" -o "$tmp/a" "$tmp/a.c" 2> /dev/null && "$tmp/a" 2> /dev/null; then checks=1; fi
one() {  # program, output, words for the message, the rest for clack; `tmp` is a folder of its own
  "$clack" build "${@:4}" -o "$tmp/p" "$1" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL $3"; exit 1; }
  "$tmp/p" > "$tmp/out" 2> "$tmp/err" || { head -20 "$tmp/err"; echo "FAIL $3: stopped"; exit 1; }
  diff "$2" "$tmp/out" || { echo "FAIL $3"; exit 1; }
}
program() {
  local f=$1 name; name=$(basename "$f" .cl)
  one "$f" "$dir/$name.txt" "$name"
  one "$f" "$dir/$name.txt" "$name --release" --release
  if [ $checks = 1 ]; then CC="$checked" one "$f" "$dir/$name.txt" "$name, memory"; fi
  cp "$f" "$tmp/f.cl"; "$clack" fmt "$tmp/f.cl" > /dev/null; one "$tmp/f.cl" "$dir/$name.txt" "$name after clack fmt"
}
checked=$tmp/checked; top=$tmp; count=0; jobs=()
bad=0  # all are waited for, also when one failed: the others still use the cache that goes at the end
finish() { for j in ${jobs[@]+"${jobs[@]}"}; do wait "$j" || bad=1; done; jobs=(); }
for f in "$dir"/*.cl; do
  count=$((count + 1)); mkdir "$top/$count"
  ( trap - EXIT; tmp=$top/$count; program "$f" ) & jobs+=($!)
  if [ ${#jobs[@]} = 6 ]; then finish; fi
done
finish
[ $bad = 0 ] || exit 1
echo "ok   $count programs print what they print in Rust"
count=0
for f in "$dir"/refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$clack" check "$f" > "$tmp/log" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not $want: $f"; exit 1; }
  count=$((count + 1))
done
echo "ok   $count programs that Rust refuses are refused"
promise() { printf 'fn least<T: Copy>(x: i64, t: T) -> i64 ensures { result >= %s } { if x < 0 { 0 } else { x } }\nfn main() { %s }\n' "$1" "$2" > "$tmp/v.cl"; "$clack" verify --strict "$tmp/v.cl" > "$tmp/log" 2>&1; }
promise 0 'println!("{} {}", least(-4, true), least(3, 1.5));' || { cat "$tmp/log"; echo "FAIL a promise that holds"; exit 1; }
if promise 1 'println!("{}", least(-4, true));'; then echo "FAIL proved: a promise that does not hold"; exit 1; fi
if promise 1 ''; then echo "FAIL proved: a promise of a function that nothing uses"; exit 1; fi
grep -q CL5010 "$tmp/log"
echo "ok   promises are proved for each type"
