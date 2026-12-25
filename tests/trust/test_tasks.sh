#!/usr/bin/env bash
# std::task: waiting points stop when a task is aborted or its time is up, and nothing after them runs. Every process
# the programs start is stopped by them.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: tasks need POSIX"; exit 0; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-tasks.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
# Only for what would never end: with the thread checker, on a busy machine, one of the programs can take more than a minute.
limit() {
  local rc=0; perl -e 'alarm 900; exec @ARGV or die' "$@" || rc=$?
  [ "$rc" -ne 142 ] || echo "stopped: not over after 900 seconds" >&2
  return "$rc"
}
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
checkers=""
for san in address thread; do
  if "${CC:-cc}" -fsanitize=$san "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=%s -g\n' "${CC:-cc}" $san > "$tmp/cc-$san"; chmod +x "$tmp/cc-$san"; checkers="$checkers $tmp/cc-$san"
  fi
done
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
for name in tasks tasks_values tasks_exits tasks_channels tasks_races tasks_closures tasks_linear tasks_generic tasks_closure_values tasks_std tasks_names tasks_net tasks_arms tasks_futures tasks_sync_fixes; do for cc in "" release $checkers; do
  rm -rf "$tmp/run"; mkdir "$tmp/run"
  case "$cc" in
    "") "$clack" build -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
    release) "$clack" build --release -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
    *) env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-${cc##*-}" "$clack" build -o "$tmp/a" "$root/tests/trust/$name.cl" ;;
  esac
  limit "$tmp/a" "$tmp/run" "$port" > "$tmp/out" 2>"$tmp/err" && diff "$root/tests/trust/$name.txt" "$tmp/out" && ! grep -q 'Sanitizer' "$tmp/err" ||
    { echo "FAIL $name.cl ${cc##*/}: $(tail -1 "$tmp/err")"; head -40 "$tmp/err"; exit 1; }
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
    println!("{}", (time::monotonic_ns() - start) / 1000000 < 60000);
}
CL
"$clack" build -o "$tmp/idle" "$tmp/idle.cl"
[ "$(limit "$tmp/idle")" = true ] || { echo "FAIL 2000 tasks"; exit 1; }
echo "ok   2000 tasks"
# an abort that comes just before a select! begins to wait is not lost: here there is always time for it
cat > "$tmp/gap.cl" <<'CL'
use std::time;
async fn both() -> i64 { select! { _ = time::sleep_ms(300000) => 1, _ = time::sleep_ms(300000) => 2 } }
async fn main() {
    let start = time::monotonic_ns();
    for i in 0..10 { let h = task::spawn(both()); time::sleep_ms(i * 5).await; h.abort(); println!("{}", h.await.is_err()); }
    println!("{}", (time::monotonic_ns() - start) / 1000000 < 200000);
}
CL
printf '#!/bin/sh\nexec %s "$@" "-DCLACK_TASK_GAP()=usleep(50000)"\n' "${CC:-cc}" > "$tmp/cc-gap"; chmod +x "$tmp/cc-gap"
env CC="$tmp/cc-gap" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-gap" "$clack" build -o "$tmp/gap" "$tmp/gap.cl"
[ "$(limit "$tmp/gap" | sort | uniq -c | tr -d ' \n')" = 11true ] || { echo "FAIL an abort before select! waits"; exit 1; }
echo "ok   an abort before select! waits"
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
refused CL3013 'async fn main() { loop { task::timeout(5, async { break; }).await; } }'
for arm in 'let r = join!(f()?, f());' 'select! { r = f()? => {}, _ = f() => {} }' 'task::spawn(f()?);' 'task::spawn(g()?.run());'; do
  refused CL2001 "async fn f() -> Result<i64, String> { Ok(1) } async fn main() -> Result<(), String> { $arm Ok(()) }"
done
echo "ok   refused programs"
# closures: what they name is owned by the task, copied for it, or refused
refused CL4004 'async fn main() { let mut n = 0; let mut inc = || n += 1; let h = task::spawn(async move { inc(); }); let _ = h.await; println!("{}", n); }'
refused CL4004 'async fn main() { let mut n = 0; let mut inc = |k: i64| { n += k; n }; let (a, b) = join!(async { inc(1) }, async { inc(2) }); println!("{} {} {}", a, b, n); }'
refused CL4004 'async fn f(x: &mut i64) { let h = task::spawn(async move { *x += 1; }); let _ = h.await; } async fn main() { let mut a = 1; f(&mut a).await; println!("{}", a); }'
refused CL4004 'struct C { n: i64 } impl C { fn add(&mut self) { self.n += 1; } async fn go(&mut self) { let h = task::spawn(async move { self.add(); }); let _ = h.await; } } async fn main() { let mut c = C { n: 1 }; c.go().await; println!("{}", c.n); }'
refused CL4003 'async fn main() { let s = String::from("x"); let f = move || s.len(); let h = std::thread::spawn(move || f()); println!("{:?} {}", h.join(), s); }'
refused CL4003 'async fn main() { let v = vec![1, 2]; for i in 0..v.len() { let h = task::spawn(async move { v[i] }); println!("{:?}", h.await); } }'
refused CL3006 'async fn main() { let h = std::thread::spawn(|x: i64| x); println!("{}", h.join().is_ok()); }'
refused CL3013 'async fn main() { loop { let h = task::spawn(async { break; }); let _ = h.await; } }'
refused CL3013 'async fn main() { loop { let f = || async { break; }; f().await; } }'
refused 'type mismatch' 'async fn main() { let h = task::spawn(async { let f = || -> Result<i64, String> { return Ok(true); }; f() }); println!("{:?}", h.await); }'
refused 'CL4005' 'fn go<T: Send>(x: T) -> task::JoinHandle<T> { task::spawn(async move { x }) } async fn main() { let v = vec![1]; let h = go(&v); println!("{}", h.await.is_ok()); }'
refused 'channel cannot carry &Vec<i64>' 'use std::task::mpsc; async fn put<T: Clone>(x: T) { let (tx, mut rx) = mpsc::unbounded_channel::<T>(); let _ = tx.send(x); println!("{}", rx.recv().await.is_some()); } async fn main() { let v = vec![1]; put(&v).await; }'
refused 'CL4001' '#[linear] struct T { id: i64 } fn main() { let t = T { id: 1 }; let h = std::thread::spawn(move || t.id); println!("{:?}", h.join()); }'
refused 'CL4001' '#[linear] struct K { id: i64 } fn go<T>(x: T) -> task::JoinHandle<i64> { task::spawn(async move { let _y = x; 1 }) } async fn main() { println!("{:?}", go(K { id: 4 }).await); }'
refused 'CL4005' 'fn main() { let v = vec![1]; let h = std::thread::spawn(|| v.len()); println!("{:?}", h.join()); }'
refused 'CL4003' 'fn main() { let h = std::thread::spawn(|| 1); let _ = h.join(); let _ = h.join(); }'
refused 'found bool' 'fn f() -> Result<i64, String> { return Ok(true); } fn main() { println!("{:?}", f()); }'
echo "ok   refused closures in tasks"
linear() {  # code, then the functions
  refused "$1" "#[linear] struct S { h: i64 } fn one() -> S { S { h: 1 } } fn mk() -> Result<S, String> { Ok(one()) } fn close(s: S) { drop(s); } async fn work() -> i64 { std::time::sleep_ms(1).await; 5 } $2"
}
main='async fn main() {'
linear CL4001 "$main let s = one(); let h = task::spawn(async move { println!(\"{}\", s.h); }); let _ = h.await; }"
linear CL4002 "$main let s = one(); let h = task::spawn(async move { close(s); }); close(s); let _ = h.await; }"
linear CL4002 "$main let s = one(); let (a, b) = join!(async { close(s); 1 }, async { 2 }); println!(\"{}\", a + b); }"
linear CL4001 "$main task::spawn(async { one() }); }"
linear CL4001 "$main let h = task::spawn(async { one() }); }"
linear CL4001 "$main let h = std::thread::spawn(|| one()); let r = h.join(); }"
linear CL4001 "$main let h = task::spawn(async { one() }); h.abort(); }"
linear CL4001 "$main let r: Result<i64, String> = async { let s = mk()?; Ok(1) }.await; println!(\"{:?}\", r); }"
linear CL4001 "async fn g() -> Result<i64, String> { Ok(1) } $main let r: Result<i64, String> = async { let s = one(); let k = g().await?; close(s); Ok(k) }.await; println!(\"{:?}\", r); }"
linear CL4001 "$main if let Ok(s) = task::timeout(100, async { one() }).await { close(s); } }"
linear CL4001 "$main select! { s = async { one() } => close(s), n = work() => println!(\"{}\", n) } }"
linear CL4001 'use std::task::mpsc; async fn main() { let (tx, rx) = mpsc::unbounded_channel::<S>(); tx.send(one()); }'
held='held where this can be stopped'
linear "$held" "$main let r = task::timeout(100, async { let s = one(); work().await; close(s); }).await; }"
linear "$held" "async fn f() { let s = one(); work().await; close(s); } $main let r = task::timeout(100, f()).await; }"
linear "$held" "async fn f() { let s = one(); work().await; close(s); } $main select! { _ = f() => {}, _ = work() => {} } }"
linear "$held" "$main let h = task::spawn(async { let s = one(); work().await; close(s); }); h.abort(); }"
linear CL4001 "$main let s = one(); let r = task::timeout(100, async { work().await; close(s); }).await; }"
linear CL4001 "$main let r = task::timeout(100, async { for s in vec![one(), one()] { close(s); work().await; } }).await; }"
echo "ok   refused linear values in tasks"
refused CL3008 'use std::sync::RwLock; fn main() { let rw = RwLock::new(1i64); let mut r = rw.read().unwrap(); *r = 2; }'
refused CL3008 'use std::sync::RwLock; fn main() { let rw = RwLock::new(vec![1i64]); let mut r = rw.read().unwrap(); r.push(2); }'
refused CL3008 'use std::task::RwLock; fn main() { let rw = RwLock::new(1i64); let mut r = rw.read(); *r = 2; }'
refused CL3008 'use std::task::RwLock; fn main() { let rw = RwLock::new(vec![1i64]); let mut r = rw.read(); r.push(2); }'
echo "ok   refused writes through read guards"
