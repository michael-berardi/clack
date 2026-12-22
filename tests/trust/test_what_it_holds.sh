#!/usr/bin/env bash
# What a list, a map, an option or a tuple holds is part of its type. In C they all look the same, so 0.5.1 compiled a `Vec<u8>` given where a
# `Vec<i64>` is expected; after `v = bytes;` the program read past the end of the list.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-held.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
refused() {  # what; the program on stdin
  cat > "$tmp/p.cl"
  if "$clack" run "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $1: accepted, printed $(head -1 "$tmp/log")"; bad=1
  elif grep -qE '^error\[CL[0-9]+\]: .*type mismatch' "$tmp/log"; then echo "ok   $1"; else echo "FAIL $1: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # output, what; the program on stdin
  cat > "$tmp/p.cl"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$1 " ]; then echo "ok   $2"; else echo "FAIL $2: expected [$1], got [${got:0:300}]"; bad=1; fi
}
refused "a variable of another type" <<'E'
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; let v: Vec<i64> = v2; println!("{}", v[3]); }
E
refused "an argument" <<'E'
fn f(v: Vec<i64>) -> i64 { v[3] }
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; println!("{}", f(v2)); }
E
refused "an argument by reference" <<'E'
fn f(v: &Vec<i64>) -> i64 { v[3] }
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; println!("{}", f(&v2)); }
E
refused "an array for a slice of something else" <<'E'
fn f(v: &[i64]) -> i64 { v[3] }
fn main() { let v2: [u8; 4] = [1,2,3,4]; println!("{}", f(&v2)); }
E
refused "an array" <<'E'
fn main() { let v2: [u8; 4] = [1,2,3,4]; let v: [i64; 4] = v2; println!("{}", v[3]); }
E
refused "a result" <<'E'
fn f() -> Vec<i64> { let v2: Vec<u8> = vec![1,2,3,4]; v2 }
fn main() { println!("{}", f()[3]); }
E
refused "a field" <<'E'
struct S { v: Vec<i64> }
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; let s = S { v: v2 }; println!("{}", s.v[3]); }
E
refused "an element" <<'E'
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; let mut vv: Vec<Vec<i64>> = vec![]; vv.push(v2); println!("{}", vv[0][3]); }
E
refused "an assignment" <<'E'
fn main() { let v2: Vec<u8> = vec![1,2,3,4]; let mut v: Vec<i64> = vec![0]; println!("{}", v[0]); v = v2; println!("{}", v[3]); }
E
refused "an assignment through a reference whose type is not written" <<'E'
fn main() {
    let mut v: Vec<i64> = vec![0]; let v2: Vec<u8> = vec![1,2,3,4];
    let o: Option<&mut Vec<i64>> = Some(&mut v);
    let r = o.unwrap(); *r = v2; println!("{}", v[3]);
}
E
refused "a number for a tuple, through such a reference" <<'E'
fn main() { let mut t: (i64,i64) = (1,2); let o = Some(&mut t); let r = o.unwrap(); *r = 42; println!("{}", t.0); }
E
refused "a struct for a number, through such a reference" <<'E'
struct B { y: i64 }
fn main() { let mut t: i64 = 1; let o = Some(&mut t); let r = o.unwrap(); *r = B { y: 2 }; println!("{}", t); }
E
refused "an option" <<'E'
fn main() { let o: Option<String> = Some(String::from("x")); let p: Option<i64> = o; println!("{}", p.unwrap()); }
E
refused "strings for numbers" <<'E'
fn main() { let o: Vec<String> = vec![String::from("x")]; let p: Vec<i64> = o; println!("{}", p[0]); }
E
refused "the variable of a loop" <<'E'
fn main() { let b: Vec<u8> = vec![1, 2, 3, 4]; let mut l: Vec<Vec<i64>> = vec![vec![0], vec![0]]; for x in &mut l { *x = b.clone(); } println!("{}", l[1][3]); }
E
refused "a map" <<'E'
fn main() { let mut m: Map<String, i64> = Map::new(); m.insert("a", 1); let mut n: Map<String, String> = Map::new(); println!("{}", n.len()); n = m; println!("{}", n.get("a").unwrap()); }
E
refused "a string for a number in an option" <<'E'
fn main() { let mut o: Option<i64> = Some(1); let q = Some(&mut o); let r = q.unwrap(); *r = Some(String::from("x")); println!("{}", o.unwrap()); }
E
prints "3 3 1 2 2 2 2 2 5 true 1" "literals take the type that is wanted" <<'E'
struct S { a: Vec<u8>, m: Map<String, Vec<i64>>, o: Option<Vec<u8>> }
fn f(v: Vec<u8>) -> Option<Vec<u8>> { Some(v) }
fn g(b: bool) -> Result<Vec<u8>, String> { if b { Ok(vec![]) } else { Err(String::from("no")) } }
fn h(v: &[u8]) -> usize { v.len() }
fn main() {
    let mut s = S { a: vec![1, 2], m: Map::new(), o: None };
    s.a = vec![3, 4, 5]; s.o = Some(vec![9]); s.m.insert("k", vec![1, 2]);
    s.a = Vec::new(); s.o = f(vec![1]); s.a = g(true).unwrap();
    let mut v: Vec<u8> = vec![0]; let o = Some(&mut v); let r = o.unwrap(); *r = vec![1, 2, 3];
    let mut w: Vec<Vec<u8>> = vec![vec![1], vec![]]; w.push(vec![2, 3]); w[0] = vec![7];
    let t: (u8, Vec<u8>) = (1, vec![2]); let a: [u8; 2] = [1, 2]; let names: Vec<&str> = vec!["a", "b"]; let n2: Vec<String> = vec!["a", "b"];
    let e: Vec<f32> = vec![1.0, 2.0]; let z: Option<u8> = Some(5); let q: Option<Option<u8>> = Some(None);
    println!("{} {} {} {} {} {} {} {} {} {} {}", v.len(), w.len(), t.1.len(), h(&a), h(&a), names.len(), n2.len(), e[1], z.unwrap(), q.is_some(), s.m.len());
}
E
exit $bad
