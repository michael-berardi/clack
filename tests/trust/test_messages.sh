#!/usr/bin/env bash
# What a program says when `unwrap`, `expect` or an assertion stops it: the text files hold what rustc's build of the same program
# says, but for no_debug.cl, which rustc refuses.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=$PWD/build/clack; DIR=$PWD/tests/trust/messages; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache CLACK_BACKTRACE=0
for f in "$DIR"/*.cl; do
  n=$(basename "$f" .cl)
  { cat "$f"; echo 'fn said(p: String) -> String { p.strip_prefix("task panicked: ").unwrap_or("?").to_string() }'; } > "$WORK/$n.cl"
  for mode in "" --release; do
    "$CLACK" build $mode -o "$WORK/p" "$WORK/$n.cl" > "$WORK/log" 2>&1 || { cat "$WORK/log"; echo "FAIL $n $mode does not build"; exit 1; }
    "$WORK/p" > "$WORK/out" 2> "$WORK/err" || { cat "$WORK/err"; echo "FAIL $n $mode"; exit 1; }
    diff "$WORK/out" "$DIR/$n.txt" || { echo "FAIL $n $mode"; exit 1; }
  done
done
# Without a task to end, the program ends, and says it on stderr with the place.
printf 'fn main() {\n    let r: Result<i32, String> = Err("no \\"x\\"".to_string());\n    r.expect("the port");\n}\n' > "$WORK/end.cl"
"$CLACK" build -o "$WORK/p" "$WORK/end.cl"
if ( "$WORK/p" ) 2> "$WORK/err"; then echo "FAIL it went on"; exit 1; fi
grep -qF 'end.cl:3: panic: the port: "no \"x\""' "$WORK/err" || { cat "$WORK/err"; echo "FAIL the text of a program that ends"; exit 1; }
# `#[should_panic(expected)]` looks for its text in the new ones.
cat > "$WORK/s.cl" <<'T'
#[test] #[should_panic(expected = "called `Result::unwrap()` on an `Err` value: \"e\"")] fn a() { let r: Result<i32, String> = Err("e".to_string()); r.unwrap(); }
#[test] #[should_panic(expected = "left: 1\n right: 2")] fn b() { assert_eq!(1, 2); }
#[test] #[should_panic(expected = "assertion failed: v.len() > 3")] fn c() { let v = vec![1]; assert!(v.len() > 3); }
#[test] #[should_panic(expected = "called `Option::unwrap()` on a `None` value")] fn d() { let o: Option<i32> = None; o.unwrap(); }
fn main() {}
T
"$CLACK" test "$WORK/s.cl" > "$WORK/out" 2>&1 || { cat "$WORK/out"; echo "FAIL should_panic"; exit 1; }
[ "$(grep -c '^PASS' "$WORK/out")" = 4 ] || { cat "$WORK/out"; echo "FAIL should_panic"; exit 1; }
# `debug_assert_eq!` and its like are not in a release.
printf 'fn main() { debug_assert!(1 > 2, "a"); debug_assert_eq!(1, 2); debug_assert_ne!(1, 1, "b"); println!("on"); }\n' > "$WORK/g.cl"
[ "$("$CLACK" run --release "$WORK/g.cl")" = on ] || { echo "FAIL debug_assert_eq! in a release"; exit 1; }
printf 'fn main() { debug_assert_eq!(1, 2); }\n' > "$WORK/g.cl"
if "$CLACK" run "$WORK/g.cl" 2> "$WORK/err"; then echo "FAIL debug_assert_eq! went on"; exit 1; fi
grep -q '^ right: 2$' "$WORK/err"
# What was printed before it stopped is there, also when nobody reads along on a terminal: glibc's abort() does not write it out.
printf 'fn main() { println!("before"); let v: Vec<i64> = Vec::new(); println!("{}", v[2]); }\n' > "$WORK/g.cl"
"$CLACK" build -o "$WORK/g" "$WORK/g.cl"; { "$WORK/g" 2> /dev/null || true; } | cat > "$WORK/out"
[ "$(cat "$WORK/out")" = before ] || { echo "FAIL a panic loses what was printed before it"; exit 1; }
# A type without what it is made for, and an impl that hangs on itself, are said; both ended the compiler.
said() { printf '%s\n' "$1" > "$WORK/k.cl"; if "$CLACK" check "$WORK/k.cl" 2> "$WORK/err"; then echo "FAIL accepted: $1"; exit 1; fi; grep -qF "$2" "$WORK/err" || { cat "$WORK/err"; echo "FAIL not said: $2"; exit 1; }; }
said 'use std::io;
fn f() -> io::Result { Ok(1) }
fn main() { let _ = f(); }' '`Result` takes two types here'
said 'struct W<T> { t: T }
fn f(x: W) -> i32 { 1 }
fn main() { f(W { t: 1 }); }' 'this type is missing what it is made for'
said 'fn main() { let x: Vec = vec![1]; println!("{:?}", x); }' 'this type is missing what is in it'
said 'trait Kind { fn kind(&self) -> i32; }
impl<T: Kind + ?Sized> Kind for T { fn kind(&self) -> i32 { (**self).kind() } }
impl<T: Kind> Kind for Option<T> { fn kind(&self) -> i32 { 1 } }
fn say<T: Kind>(t: T) { println!("{}", t.kind()); }
fn main() { say(Some(1)); }' 'hangs on itself'
