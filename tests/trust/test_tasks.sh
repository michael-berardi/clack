#!/usr/bin/env bash
# std::task: waiting points stop when a task is aborted or its time is up, and nothing after them runs. Every process
# the programs start is stopped by them.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: tasks need POSIX"; exit 0; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-tasks.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
limit() { perl -e 'alarm 60; exec @ARGV or die' "$@"; }
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
checkers=""
for san in address thread; do
  if "${CC:-cc}" -fsanitize=$san "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=%s -g\n' "${CC:-cc}" $san > "$tmp/cc-$san"; chmod +x "$tmp/cc-$san"; checkers="$checkers $tmp/cc-$san"
  fi
done
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
for name in tasks tasks_values; do for cc in "" release $checkers; do
  rm -rf "$tmp/run"; mkdir "$tmp/run"
  case "$cc" in
    "") "$clack" build -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
    release) "$clack" build --release -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
    *) env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-${cc##*-}" "$clack" build -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
  esac
  limit "$tmp/a" "$tmp/run" "$port" > "$tmp/out" 2>"$tmp/err" && diff "$root/tests/trust/$name.txt" "$tmp/out" && ! grep -q 'Sanitizer' "$tmp/err" ||
    { echo "FAIL $name.cl ${cc##*/}"; head -40 "$tmp/err"; exit 1; }
done; echo "ok   $name.cl"; done
# thousands of waiting tasks cost no CPU, and stopping them takes time in proportion to their number
cat > "$tmp/idle.cl" <<'CL'
use std::time;
use std::sync;
async fn wait(rx: i64) -> bool { sync::channel_recv(rx).await.is_some() }
async fn main() {
    let rx = sync::channel_new();
    let mut all: Vec<JoinHandle<bool>> = Vec::new();
    for _ in 0..2000 { all.push(task::spawn(wait(rx))); }
    time::sleep_ms(200).await;
    let start = time::monotonic_ns();
    for h in all { h.abort(); let _ = h.await; }
    println!("{}", (time::monotonic_ns() - start) / 1000000 < 5000);
}
CL
"$clack" build -o "$tmp/idle" "$tmp/idle.cl"
[ "$(limit "$tmp/idle")" = true ] || { echo "FAIL 2000 tasks"; exit 1; }
echo "ok   2000 tasks"
refused() {  # code, then the program
  printf '%s\n' "$2" > "$tmp/no.cl"
  ! "$clack" check "$tmp/no.cl" > "$tmp/log" 2>&1 && grep -q "$1" "$tmp/log" || { echo "FAIL not refused: $2"; cat "$tmp/log"; exit 1; }
}
refused CL4003 'fn main() { let v = vec![1]; let h = task::spawn(async move { v.len() }); println!("{}", v.len()); }'
refused CL3013 'fn f() -> Result<(), String> { Ok(()) } fn main() -> Result<(), String> { let a = async { f()?; 1 }; Ok(()) }'
refused CL2001 'fn f() -> Result<i64, String> { Ok(1) } fn main() -> Result<(), String> { let a = task::timeout(5, f()?); Ok(()) }'
echo "ok   refused programs"
