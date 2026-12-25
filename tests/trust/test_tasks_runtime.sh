#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: tasks need POSIX"; exit 0; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-tasks-rt.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
checkers=""
for san in address thread; do
  if "${CC:-cc}" -fsanitize=$san "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=%s -g\n' "${CC:-cc}" $san > "$tmp/cc-$san"; chmod +x "$tmp/cc-$san"; checkers="$checkers $tmp/cc-$san"
  fi
done
for cc in "" release $checkers; do
  case "$cc" in
    "") "$clack" build -o "$tmp/a" "$root/tests/trust/tasks_runtime.cl" ;;
    release) "$clack" build --release -o "$tmp/a" "$root/tests/trust/tasks_runtime.cl" ;;
    *) env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-${cc##*-}" "$clack" build -o "$tmp/a" "$root/tests/trust/tasks_runtime.cl" ;;
  esac
  "$tmp/a" > "$tmp/out" 2>"$tmp/err" && diff "$root/tests/trust/tasks_runtime.txt" "$tmp/out" && ! grep -q 'Sanitizer' "$tmp/err" ||
    { echo "FAIL tasks_runtime.cl ${cc##*/}: $(tail -1 "$tmp/err")"; cat "$tmp/out"; head -40 "$tmp/err"; exit 1; }
done
echo "ok   tasks_runtime.cl"
