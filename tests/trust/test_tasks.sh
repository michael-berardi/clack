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
for name in tasks tasks_values tasks_exits tasks_channels tasks_races; do for cc in "" release $checkers; do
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
  ! "$clack" build -o "$tmp/no" "$tmp/no.cl" > "$tmp/log" 2>&1 && grep -q "$1" "$tmp/log" || { echo "FAIL not refused: $2"; cat "$tmp/log"; exit 1; }
}
refused CL4003 'fn main() { let v = vec![1]; let h = task::spawn(async move { v.len() }); println!("{}", v.len()); }'
refused CL2001 'fn f() -> Result<i64, String> { Ok(1) } fn main() -> Result<(), String> { let a = task::timeout(5, f()?); Ok(()) }'
refused 'channel cannot carry &Vec<i64>' 'use std::task::mpsc; async fn main() { let (tx, mut rx) = mpsc::unbounded_channel(); { let v = vec![1]; tx.send(&v); } let r = rx.recv().await.unwrap(); println!("{}", r[0]); }'
refused 'channel cannot carry H' 'use std::task::mpsc; struct H { r: &Vec<i64> } async fn main() { let (tx, mut rx) = mpsc::unbounded_channel(); { let v = vec![1]; tx.send(H { r: &v }); } println!("{}", rx.recv().await.is_some()); }'
refused 'H holds a reference' 'struct H { r: &Vec<i64> } async fn f(h: H) -> i64 { h.r[0] } fn start() -> JoinHandle<i64> { let v = vec![1]; task::spawn(f(H { r: &v })) } async fn main() { println!("{:?}", start().await); }'
refused CL4003 'use std::task::mpsc; async fn main() { let (tx, rx) = mpsc::unbounded_channel::<Vec<i64>>(); let v = vec![1]; tx.send(v); println!("{}", v.len()); }'
refused CL4003 'use std::task::mpsc; async fn main() { let (tx, rx) = mpsc::unbounded_channel::<i64>(); drop(tx); tx.send(1); }'
refused 'expected String, found i64' 'use std::task::mpsc; async fn main() { let (tx, rx) = mpsc::unbounded_channel(); tx.send(1); tx.send("two"); }'
refused 'what this channel carries is not known' 'use std::task::mpsc; async fn main() { let (tx, mut rx) = mpsc::unbounded_channel(); println!("{}", rx.recv().await.is_some()); }'
refused 'take the receiver out' 'use std::task::watch; struct S { rx: watch::Receiver<i64> } async fn main() { let (tx, rx) = watch::channel(1); let s = S { rx: rx }; select! { m = s.rx.changed() => println!("{:?}", m), _ = std::time::sleep_ms(5) => {} } }'
refused CL3013 'async fn main() { loop { task::timeout(5, async { break; }).await; } }'
for arm in 'let r = join!(f()?, f());' 'select! { r = f()? => {}, _ = f() => {} }' 'task::spawn(f()?);' 'task::spawn(g()?.run());'; do
  refused CL2001 "async fn f() -> Result<i64, String> { Ok(1) } async fn main() -> Result<(), String> { $arm Ok(()) }"
done
echo "ok   refused programs"
