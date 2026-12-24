#!/usr/bin/env bash
# A type that is not written (`Vec::new()`, `None`, the `_` of `Vec<Vec<_>>`) is told by what the value is used for. Before, it was a list of i64
# wherever no `push` said otherwise, and a `_` anywhere in a type let every other type in, so a program could read past the end of a list.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-open.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
refused() {  # words of the message, what; the program on stdin
  cat > "$tmp/p.cl"
  if "$clack" run "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $2: accepted, printed $(head -1 "$tmp/log")"; bad=1
  elif grep -qE "^error\\[CL[0-9]+\\]: .*$1" "$tmp/log"; then echo "ok   $2"; else echo "FAIL $2: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # output, what; the program on stdin
  cat > "$tmp/p.cl"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$1 " ]; then echo "ok   $2"; else echo "FAIL $2: expected [$1], got [${got:0:300}]"; bad=1; fi
}
refused "type mismatch: expected &&Vec, found &Vec" "a reference where one to a reference is held" <<'E'
fn bad(v: &Vec<u8>) -> &&Vec<u8> {
    let r0: &Vec<u8> = v;
    let mut a: &_;
    if false { a = &r0; } else { a = &*v; }
    a
}
fn main() { let v: Vec<u8> = vec![1, 2, 3, 4]; println!("{}", (*bad(&v))[3]); }
E
refused "type mismatch: expected &&Vec<u8>, found &Vec<u8>" "the same without a function" <<'E'
fn main() { let v: Vec<u8> = vec![1, 2, 3, 4]; let r0 = &v; let mut a: &_; a = &r0; if true { a = &v; } println!("{}", (*a)[3]); }
E
prints "3 3 2 7" "references to references" <<'E'
fn main() {
    let v = vec![1, 2, 3]; let r = &v; let rr = &r; let rrr = &rr; println!("{} {} {}", r.len(), rr.len(), (**rrr)[1]);
    let mut n = 5; let mut m = &mut n; let mm = &mut m; **mm = 7; println!("{}", n);
}
E
export CLACK_T_FILE="$tmp/t.txt" CLACK_T_WORD=hello CLACK_T_DIR="$tmp/one"; printf hello > "$CLACK_T_FILE"; mkdir "$tmp/one"; : > "$tmp/one/abc"
prints "5 5 5 5 Ok(hello) 5 7 84 abc 104 true 5 8 15 9 unset dflt" "what the library gives as the plain value is that, also from a variable, a block, a branch, a list or a tuple" <<'E'
fn main() {
    let s = std::env::var("CLACK_T_WORD"); println!("{}", s.len());
    let t = { std::env::var("CLACK_T_WORD") }; println!("{}", t.len());
    let u = if t.len() > 0 { std::env::var("CLACK_T_WORD") } else { std::env::var("HOME") }; println!("{}", u.len());
    let f = std::env::var("CLACK_T_FILE"); println!("{}", { std::fs::read_to_string(f) }.len());
    let r = std::fs::read_to_string(f); println!("{}", r); println!("{}", r.len());
    let j = std::json::parse("{\"a\":7}"); println!("{}", j.get("a").as_i64());
    let n = "42".parse_i64(); println!("{}", twice(n));
    let d = std::fs::read_dir(std::env::var("CLACK_T_DIR")); for x in d { println!("{}", x); }
    let b = std::fs::read_bytes(f); println!("{}", b[0]);
    let k = s; println!("{}", k.contains("ell"));
    let p = (std::env::var("CLACK_T_WORD"), "7".parse_i64()); println!("{} {}", p.0.len(), p.1 + 1);
    let v = vec!["7".parse_i64(), "8".parse_i64()]; println!("{}", v[0] + v[1]);
    let w = vec![1, "9".parse_i64()]; println!("{}", w[1]);
    let e = std::env::var("CLACK_T_NOT_SET"); if e.is_none() { println!("unset"); } println!("{}", e.unwrap_or("dflt".to_string()));
}
fn twice(n: i64) -> i64 { n * 2 }
E
refused "this is an Option<String>, not the value in it" "a program's own option from a branch" <<'E'
fn pick() -> Option<String> { Some("abc".to_string()) }
fn main() { let s = if true { pick() } else { None }; println!("{}", s.len()); }
E
refused "type mismatch: expected String, found Option<String>" "a program's own option put into a variable with a library value" <<'E'
fn pick() -> Option<String> { Some("own".to_string()) }
fn main() { let mut s = std::env::var("HOME"); s = pick(); println!("{}", s.len()); }
E
prints "5 3 5 true 4 abc" "a variable with a library value takes another one, or a plain one" <<'E'
fn main() {
    let mut s = std::env::var("CLACK_T_WORD"); println!("{}", s.len());
    s = "abc".to_string(); println!("{}", s.len());
    s = std::env::var("CLACK_T_WORD"); println!("{}", s.len());
    s = std::env::var("CLACK_T_NOT_SET"); println!("{}", s.is_none());
    let mut n = "42".parse_i64(); n = 4; let q: i64 = n; println!("{}", q);
    let mut r = std::fs::read_to_string(std::env::var("CLACK_T_FILE")); for i in 0..3 { r = "abc".to_string(); } println!("{}", r.unwrap());
}
E
refused "this is an Option<String>, not the value in it" "a program's own option from a later arm" <<'E'
fn main() {
    let mut v = Vec::new(); v.push(Some("hi".to_string())); v.push(None);
    let s = if false { std::env::var("HOME") } else { v[1] }; println!("{}", s.len());
}
E
refused "take the value out first, or write that type where the variable is made" "a variable with a library value lent with &mut" <<'E'
fn main() { let mut s = std::env::var("HOME"); let p = &mut s; *p = None; println!("{}", s.len()); }
E
prints "true true" "the same with its type written" <<'E'
fn set(p: &mut Option<String>) { *p = None; }
fn main() { let mut s: Option<String> = std::env::var("CLACK_T_WORD"); println!("{}", s.is_some()); set(&mut s); println!("{}", s.is_none()); }
E
while IFS= read -r how; do
    refused "take the value out first, or lend it with" "a library value given for a &mut: $how" <<E
fn set(p: &mut Option<String>) { *p = None; }
fn pass(p: &mut Option<String>) -> &mut Option<String> { p }
struct W { p: &mut Option<String> }
impl W { fn put(&self, q: &mut Option<String>) { *q = None; } }
fn main() { let s = std::env::var("HOME"); let mut own: Option<String> = None; let mut p: &mut Option<String> = &mut own; $how println!("{}", s.len()); }
E
done <<'E'
set(s);
let q = pass(s); *q = None;
let q: &mut Option<String> = s; *q = None;
p = s; *p = None;
set(if true { s } else { s });
let w = W { p: s }; *w.p = None;
let w = W { p: p }; w.put(s);
let mut l: Vec<&mut Option<String>> = Vec::new(); l.push(s); *l[0] = None;
let l: Vec<&mut Option<String>> = vec![s]; *l[0] = None;
let t: (&mut Option<String>, i64) = (s, 1); *t.0 = None;
let o: Option<&mut Option<String>> = Some(s);
E
refused "take the value out first, or lend it with" "one library value given for two &mut" <<'E'
fn f(a: &mut Result<Vec<u8>, String>, b: &mut Result<Vec<u8>, String>) { match b { Ok(v) => { let e = &v[0]; *a = Err("x".to_string()); println!("{}", *e); } Err(_) => {} } }
fn main() { let v = std::encoding::hex::decode("4142"); f(v, v); }
E
refused "cannot be changed through a shared reference" "a library value lent with & for a &mut" <<'E'
fn main() { let v = std::encoding::hex::decode("4142"); let l: Vec<&mut Vec<u8>> = vec![&v, &v]; l[0].push(1); println!("{}", v.len()); }
E
prints "5 5 5 5 5 true true 42" "a library value given to one who only looks at it" <<'E'
fn n(p: &String) -> i64 { p.len() as i64 }
fn m(p: &str) -> i64 { p.len() as i64 }
fn has(p: &Option<String>) -> bool { p.is_some() }
fn k(p: &i64) -> i64 { *p }
fn main() {
    let s = std::env::var("CLACK_T_WORD"); let mut l: Vec<&String> = Vec::new(); l.push(&s);
    println!("{} {} {} {} {} {} {} {}", n(s), n(&s), m(s), m(&s), l[0].len(), has(s), has(&s), k("42".parse_i64()));
}
E
refused "conflicting access to borrowed value" "a library value replaced while a reference into it is in use" <<'E'
fn id(p: &Vec<u8>) -> &u8 { &p[0] }
fn main() { let mut s = std::encoding::hex::decode("4142"); let e = id(s); s = std::encoding::hex::decode("43"); println!("{}", *e); }
E
prints "2 2 65" "a list the library gives, by its name" <<'E'
fn id(p: &Vec<u8>) -> usize { p.len() }
struct P { data: &Vec<u8> }
fn main() { let s = std::encoding::hex::decode("4142"); let p = P { data: s }; println!("{} {} {}", id(s), id(&s), p.data[0]); }
E
refused "reference escapes its local storage" "a library value of a function lent to a field that outlives it" <<'E'
struct P { data: &Vec<u8> }
fn load() -> P { let v = std::encoding::hex::decode("4142"); P { data: v } }
fn main() { let p = load(); println!("{}", p.data[0]); }
E
refused "reference escapes its local storage" "a library value of a block lent to a variable outside" <<'E'
fn main() { let r: &String = { let s = std::env::var("HOME"); s }; println!("{}", r); }
E
prints "2 2 65 65 2 2" "a list that the library decoded, lent as what is in it" <<'E'
struct P { data: &Vec<u8> }
fn f(v: &Vec<u8>) -> usize { v.len() }
fn id(p: &Vec<u8>) -> &u8 { &p[0] }
fn main() {
    let mut s = std::encoding::hex::decode("4142"); println!("{} {}", f(s), f(&s)); { let e = id(s); println!("{}", *e); }
    { let p = P { data: s }; let q = P { data: &s }; println!("{} {}", p.data[0], q.data.len()); }
    s = std::encoding::base64::decode("QUI="); let r: &Vec<u8> = &s; println!("{}", r.len());
}
E
refused "reference escapes its local storage" "a library value without a name lent to a field that outlives it" <<'E'
struct P { data: &Vec<u8> }
fn main() { let mut l: Vec<P> = vec![]; for i in 0..3 { l.push(P { data: std::encoding::hex::decode("4142") }); } println!("{}", l[0].data[0]); }
E
refused "take the value out first, or lend it with" "a library value where a && is expected" <<'E'
fn k(p: &&Option<String>) -> bool { p.is_some() }
fn main() { let s = std::env::var("HOME"); println!("{}", k(s)); }
E
prints "5 5 5" "a library value behind a reference" <<'E'
fn main() {
    let s = std::env::var("CLACK_T_WORD"); let r = &s; println!("{} {}", (*r).len(), r.len());
    let mut q = &s; let t = std::env::var("CLACK_T_WORD"); q = &t; println!("{}", q.len());
}
E
refused "type mismatch: expected &String, found &Option<String>" "a reference to a program's own option in its place" <<'E'
fn main() { let s = std::env::var("HOME"); let mut r = &s; let own: Option<String> = None; r = &own; println!("{}", r.len()); }
E
refused "this is an Option<String>, not the value in it" "one that a function made of a library value" <<'E'
fn pick() -> Option<String> { let s = std::env::var("HOME"); s }
fn main() { let s = pick(); println!("{}", s.len()); }
E
refused "this is an Option<String>, not the value in it" "one that a let says is an option" <<'E'
fn main() { let o: Option<String> = std::env::var("HOME"); println!("{}", o.len()); }
E
refused "this is an Option<String>, not the value in it" "what a map gives" <<'E'
fn main() { let mut m: Map<String, String> = Map::new(); m.insert("a", "xyz"); println!("{}", m.get("a").len()); }
E
prints "0 yy 2 0 0 0 q 1.5 a,a,x,yy u yy deep 0" "a list or map that starts empty and is typed by its use" <<'E'
struct S { names: Vec<String>, m: Map<String,f64> }
fn count(v: Vec<String>) -> usize { v.len() }
fn cr(v: &Vec<String>) -> usize { v.len() }
fn add(v: &mut Vec<String>) { v.push("x".to_string()); v.push("yy".to_string()); }
fn ret() -> Vec<String> { let v = Vec::new(); v }
fn ret2(c: bool) -> Option<Vec<u8>> { let v = vec![]; if c { return Some(v); } None }
fn ret3() -> Result<Map<String,String>,String> { let m = Map::new(); Ok(m) }
fn main() {
    let v = Vec::new(); println!("{}", count(v));
    let mut w = vec![]; add(&mut w); println!("{} {}", w[1], cr(&w));
    println!("{} {} {}", ret().len(), ret2(true).unwrap().len(), ret3().unwrap().len());
    let n = Vec::new(); let mut m = Map::new(); m.set("k", 1.5);
    let mut s = S { names: n, m: m }; s.names.push("q".to_string()); println!("{} {}", s.names[0], s.m.get("k").unwrap());
    let mut z = Vec::new(); for i in 0..3 { if i > 0 { z.push("a".to_string()); } } add(&mut z); println!("{}", z.join(","));
    let mut e = Vec::new(); let f = vec!["u".to_string()]; e = f; println!("{}", e[0]);
    let a = Vec::new(); let mut b = Vec::new(); b = a; add(&mut b); println!("{}", b[1]);
    let mut vv = Vec::new(); let inner = Vec::new(); vv.push(inner); vv[0].push("deep".to_string()); println!("{}", vv[0][0]);
    let q = Vec::new(); println!("{}", q.len() + 0 * cr(&vec![]));
}
E
prints "1 0 9 4 1 a 0 0 1.5 k 199" "lists in lists, options, tuples, branches and loops" <<'E'
fn f(v: &Vec<Vec<String>>) -> usize { v.len() }
fn g(o: Option<Vec<u8>>) -> usize { match o { Some(v) => v.len(), None => 9 } }
fn t(p: (Vec<String>, i64)) -> i64 { p.1 }
fn main() {
    let mut vv = Vec::new(); vv.push(Vec::new()); println!("{}", f(&vv));
    let o = Some(Vec::new()); println!("{}", g(o));
    let n = None; println!("{}", g(n));
    let p = (Vec::new(), 4); println!("{}", t(p));
    let mut u: Vec<Vec<_>> = Vec::new(); u.push(vec!["a".to_string()]); println!("{} {}", f(&u), u[0][0]);
    let c = true; let w = if c { Vec::new() } else { vec!["z".to_string()] }; println!("{}", w.len());
    let m = match 3 { 3 => vec![], _ => vec![1u8] }; println!("{}", m.len());
    let mut l = Vec::new(); loop { l.push(1.5); if l.len() > 2 { break; } } println!("{}", l[2]);
    let mut r = Vec::new(); let s = "k".to_string(); if c { r.push(&s); } println!("{}", r[0]);
    let mut self_v = Vec::new(); for i in 0..200 { self_v.push(i); } println!("{}", self_v[199]);
}
E
prints "0" "None" <<'E'
fn f(x: Option<String>) -> i64 { match x { Some(s) => 1, None => 0 } }
fn main() { let x = None; println!("{}", f(x)); }
E
prints "3" "the error type of an Ok" <<'E'
fn f(x: Result<i64,Vec<u8>>) -> i64 { match x { Ok(s) => s, Err(_) => 0 } }
fn main() { let x = Ok(3); println!("{}", f(x)); }
E
prints "4" "a written part of a type and an open one" <<'E'
fn main() { let v: Vec<Vec<u8>> = vec![vec![1, 2, 3, 4]]; let mut a: Vec<Vec<_>>; a = v; println!("{}", a[0][3]); }
E
prints "255 4" "an array and a reference with an open type" <<'E'
fn main() { let v: [_; 3] = [1u8,2,250]; println!("{}", v[2] + 5); let x = 4; let r: &_ = &x; println!("{}", *r); }
E
prints "7" "small numbers fit the type that is found later" <<'E'
fn f(v: &Vec<u8>) -> u8 { v[1] }
fn main() { let mut v = Vec::new(); for i in 0..2 { v.push(7); } println!("{}", f(&v)); }
E
prints "1" "a list of references stays one" <<'E'
fn main() { let a: i64 = 1; let v: Vec<_> = vec![&a]; println!("{}", v[0]); }
E
refused "type mismatch" "an open part of a type is one type, not any" <<'E'
fn main() {
    let v: Vec<Vec<u8>> = vec![vec![1, 2, 3, 4]];
    let mut a: Vec<Vec<_>>;
    a = v;
    let b: Vec<Vec<i64>> = a;
    println!("{}", b[0][3]);
}
E
refused "type mismatch" "an option in a list" <<'E'
fn main() { let v: Vec<u8> = vec![1,2,3,4]; let a: Vec<Option<_>> = vec![Some(v)]; for x in a { let w: Vec<i64> = x.unwrap(); println!("{}", w[3]); } }
E
refused "type mismatch" "a map with an open key" <<'E'
fn f(m: Map<String,i64>) -> usize { m.len() }
fn main() { let mut m: Map<String,u8> = Map::new(); m.set("a", 1); let a: Map<_,i64> = m; println!("{}", f(a)); }
E
refused "type mismatch" "a list filled in a loop" <<'E'
fn main() { let mut a = Vec::new(); let b: Vec<u8> = vec![1,2,3,4]; let mut k = 0; while k < 1 { a = b; k = k + 1; break; } let c: Vec<i64> = a; println!("{}", c[3]); }
E
refused "type mismatch" "a variable that starts as None" <<'E'
fn main() { let mut a = None; let b: Vec<u8> = vec![1,2,3,4]; a = Some(b); let c: Option<Vec<i64>> = a; println!("{}", c.unwrap()[3]); }
E
refused "type mismatch" "a reference with an open type" <<'E'
fn main() { let v: [_; 4] = [1u8,2,3,4]; let w: &_ = &v; let c: &[i64] = w; println!("{}", c[3]); }
E
refused "type mismatch" "a bare Vec" <<'E'
fn main() { let b: Vec<u8> = vec![1,2,3,4]; let mut a: Vec; a = b; let c: Vec<i64> = a; println!("{}", c[3]); }
E
refused "type mismatch" "two uses that disagree" <<'E'
fn a(v: &Vec<u8>) -> usize { v.len() }
fn b(v: &Vec<String>) -> usize { v.len() }
fn main() { let v = Vec::new(); println!("{} {}", a(&v), b(&v)); }
E
refused "integer literal outside target type range" "a number too large for the type found later" <<'E'
fn f(v: &Vec<u8>) -> u8 { v[1] }
fn main() { let mut v = Vec::new(); for i in 0..2 { v.push(300); } println!("{}", f(&v)); }
E
refused "type mismatch" "what ? hands on" <<'E'
fn bad() -> Result<i64, Vec<u8>> { Err(vec![1u8, 2, 3, 4]) }
fn wrap() -> Result<i64, Vec<i64>> { let x = bad()?; Ok(x) }
fn main() { match wrap() { Ok(_) => {}, Err(v) => println!("{}", v[3]) } }
E
refused "type mismatch" "a number that ? hands on" <<'E'
fn a() -> Result<i64,i64> { Err(300) }
fn b() -> Result<i64,u8> { let x = a()?; Ok(x) }
fn main() { match b() { Ok(_) => {}, Err(e) => println!("{}", e) } }
E
refused "the type of a field cannot be left open" "a field" <<'E'
struct S { v: Vec<_> }
fn main() { let s = S { v: vec![1u8] }; println!("{}", s.v.len()); }
E
refused "the type of a parameter cannot be left open" "a parameter" <<'E'
fn f(v: Vec) -> usize { v.len() }
fn main() { println!("{}", f(vec![1u8])); }
E
prints "4 7 4 9" "a reference whose type is open" <<'E'
fn main() {
    let v: Vec<u8> = vec![1, 2, 3, 4]; let mut n: u8 = 42;
    let mut a: &_; a = &v; let mut m: &mut _; m = &mut n; *m = 7;
    let mut o: Option<&_> = None; o = Some(&v); let mut r: Result<&_, String> = Err("x".to_string()); let w: Vec<u8> = vec![9]; r = Ok(&w);
    println!("{} {} {} {}", a[3], n, o.unwrap()[3], r.unwrap()[0]);
}
E
for open in 'let mut a: &_; a = &v;' 'let a: &_ = &v;' 'let mut o: Option<&_> = None; o = Some(&v); let a = o.unwrap();' 'let mut l: Vec<_> = vec![]; l.push(&v); let a = l[0];'; do
  refused "type mismatch: expected &Vec<i64>, found &Vec<u8>" "read as another type: $open" <<E
fn f(x: &Vec<i64>) -> i64 { x[3] }
fn main() { let v: Vec<u8> = vec![1, 2, 3, 4]; $open println!("{}", f(a)); }
E
done
refused "type mismatch: expected &i64, found &u8" "written as another type" <<'E'
fn main() { let mut v: u8 = 42; let mut a: &mut _; a = &mut v; let b: &mut i64 = a; *b = 999999999; println!("{}", v); }
E
# An option or result of the program's own is not the value in it, whatever way it came.
own='struct O { o: Option<u8> } impl O { fn get(&self) -> Option<u8> { self.o } } fn err() -> Result<i64, Option<u8>> { Err(None) }'
for use in 'let a: Vec<Option<u8>> = vec![None]; let mut b: Vec<u8> = vec![]; b.push(a[0]);' 'let x: u8 = (Some(7u8), 1).0;' \
  'let mut v = vec![]; v.push(O { o: None }); let mut b: Vec<u8> = vec![]; b.push(v[0].get());' 'let v: Vec<u8> = vec![1, O { o: None }.get()];'; do
  refused "expected u8, found Option" "$use" <<E
$own
fn main() { $use println!("x"); }
E
done
refused "expected u8, found Option<u8>" "an error handed on by ?" <<E
$own
fn wrap() -> Result<i64, u8> { let x = err()?; Ok(x) }
fn main() { println!("{}", wrap().is_ok()); }
E
for use in 'o[0]' 'o.len()'; do
  refused "this is an Option<Vec<u8>>, not the value in it" "$use" <<E
fn main() { let mut o = None; o = Some(vec![7u8]); println!("{}", $use); }
E
done
# A loop over an Option gives what is in it, as in Rust.
refused 'expected i64, found Vec<u8>' 'for x in o' <<'E'
fn main() { let mut o = None; o = Some(vec![7u8]); println!("{}", { let mut n = 0; for x in o { n = x; } n }); }
E
prints "42 7 3 true" "what the library gives, taken out" <<'E'
fn main() { let s = "42".parse_i64().unwrap(); let t: i64 = "7".parse_i64().unwrap(); let o: Option<i64> = Some(3); println!("{} {} {} {}", s, t, o.to_string(), std::env::var("PATH").is_some()); }
E
if command -v rustc >/dev/null && command -v python3 >/dev/null; then  # generated programs, compared with rustc
  TMPDIR="$tmp" python3 "$root/tests/trust/gen_open_types.py" "$clack" 1 60 4 || bad=1
fi
[ $bad = 0 ] && echo "PASS open types" || exit 1
