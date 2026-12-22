#!/usr/bin/env bash
# A `&mut` reached through a field, an element, a wrapper, a pattern or a loop variable is still one reference: it is
# never lent twice at once, never outlives what it refers to, and what it came from is not consumed while it lives.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-borrows.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
bad=0
common='struct L { n: i64 }
struct H { r: &mut L }
struct Boxed { s: String }
fn both(a: &mut L, b: &mut L) { a.n = 1; b.n = 2; }
fn eat(b: Boxed) -> usize { b.s.len() }
fn id(r: &mut L) -> &mut L { r }
fn wrap(x: &mut L) -> Option<&mut L> { Some(x) }
impl L {
    fn me(&mut self) -> &mut L { &mut *self }
    fn mix(&mut self, other: &mut L) { self.n = 10; other.n = 20; }
    fn bump(&self, l: &mut L) { l.n = l.n + self.n; }
    fn done(self) -> i64 { self.n }
}
impl Boxed { fn done(&self) -> usize { self.s.len() } }
'
program() { printf '%s\n%s\n' "$common" "$1" > "$tmp/p.cl"; }
refused() {  # what, program, error
  program "$2"
  if "$clack" check "$tmp/p.cl" > "$tmp/out" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q "${3:-CL400[345]}" "$tmp/out"; then echo "ok   $1"
  else echo "FAIL $1: $(head -1 "$tmp/out")"; bad=1; fi
}
prints() {
  program "$2"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tail -1) || true
  if [ "$got" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: expected [$3], got [$got]"; bad=1; fi
}
refused "a field behind *l, twice" 'fn two(a: &mut i64, b: &mut i64) { *a = 1; *b = 2; } fn f(l: &mut L) { two(&mut (*l).n, &mut (*l).n); } fn main() { let mut l = L { n: 0 }; f(&mut l); }'
refused "through a reference to a reference" 'fn f(rr: &mut &mut L) { both(&mut **rr, &mut **rr); } fn main() { let mut l = L { n: 0 }; let mut r = &mut l; f(&mut r); }'
refused "owner consumed while its field is lent" 'fn main() { let mut b = Boxed { s: "x" }; let r = &mut b; let s = &mut r.s; eat(b); println!("{}", s.len()); }'
refused "vector cleared while an element is lent" 'fn main() { let mut v: Vec<String> = Vec::new(); v.push("x"); let r = &mut v; let s = &mut r[0]; v.clear(); println!("{}", s.len()); }'
refused "a reference held in a struct" 'fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; let a = &mut *h.r; let b = &mut *h.r; a.n = 1; b.n = 2; }'
refused "a struct field passed twice" 'fn f(h: &mut H) { both(h.r, h.r); } fn main() { let mut l = L { n: 0 }; let mut h = H { r: &mut l }; f(&mut h); }'
refused "a vector element passed twice" 'fn main() { let mut l = L { n: 0 }; let mut v: Vec<&mut L> = Vec::new(); v.push(&mut l); both(v[0], v[0]); }'
refused "an array element passed twice" 'fn main() { let mut l = L { n: 0 }; let mut a: [&mut L; 1] = [&mut l]; both(a[0], a[0]); }'
refused "a match binding passed twice" 'fn main() { let mut l = L { n: 0 }; let o = Some(&mut l); match o { Some(r) => { both(r, r); } None => {} } }'
refused "a loop variable passed twice" 'fn main() { let mut l = L { n: 0 }; let mut v: Vec<&mut L> = Vec::new(); v.push(&mut l); for r in v { both(r, r); } }'
refused "two wrappers of one reference" 'fn f(l: &mut L) { let a = wrap(l); let b = wrap(l); both(a.unwrap(), b.unwrap()); } fn main() { let mut l = L { n: 0 }; f(&mut l); }'
refused "holder consumed while its reference is lent" 'fn touch(h: H) { h.r.n = 1; } fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; let a = &mut *h.r; touch(h); a.n = 2; }'
refused "receiver passed to its own method" 'fn f(l: &mut L) { l.mix(l); } fn main() { let mut l = L { n: 0 }; f(&mut l); }'
refused "a wrapper of a local is returned" 'fn f() -> Option<&mut L> { let mut x = L { n: 4 }; wrap(&mut x) } fn main() { println!("{}", f().is_some()); }'
refused "a local stored through a longer-lived slot" 'fn store(slot: &mut &mut L, v: &mut L) { *slot = v; } fn main() { let mut a = L { n: 1 }; let mut r = &mut a; { let mut b = L { n: 2 }; store(&mut r, &mut b); } println!("{}", r.n); }'
refused "a consuming method called twice, another type sharing its name" 'fn main() { let a = L { n: 1 }; println!("{}", a.done()); println!("{}", a.done()); }'
prints "a reference may be advanced through a call" 'fn walk(mut r: &mut L) -> i64 { r = id(r); r.n } fn main() { let mut l = L { n: 7 }; println!("{}", walk(&mut l)); }' 7
prints "a method may return its receiver" 'fn f(l: &mut L) -> &mut L { l.me() } fn main() { let mut l = L { n: 8 }; println!("{}", f(&mut l).n); }' 8
prints "a method may borrow the same argument again" 'fn f(s: &L, l: &mut L) { s.bump(l); s.bump(l); } fn main() { let s = L { n: 2 }; let mut l = L { n: 0 }; f(&s, &mut l); println!("{}", l.n); }' 4
prints "a field may be returned by reference" 'fn n(l: &mut L) -> &mut i64 { &mut l.n } fn main() { let mut l = L { n: 5 }; let r = n(&mut l); *r = 9; println!("{}", l.n); }' 9
prints "a held reference may be used once the other ended" 'fn f(r: &mut L) { let s = id(&mut *r); s.n = 1; r.n = 2; } fn main() { let mut l = L { n: 0 }; f(&mut l); println!("{}", l.n); }' 2
# What is reachable through a reference is held like the variable itself, and stores are followed to what they reach.
refused "a local stored behind a parameter" 'struct P { p: &i64 } fn stash(h: &mut P) { let x: i64 = 42; h.p = &x; } fn main() { let a: i64 = 1; let mut h = P { p: &a }; stash(&mut h); println!("{}", *h.p); }'
refused "a local pushed onto a parameter" 'fn stash(v: &mut Vec<&i64>) { let x: i64 = 42; v.push(&x); } fn main() { let mut v: Vec<&i64> = Vec::new(); stash(&mut v); println!("{}", *v[0]); }'
refused "a local written through a reference to a reference" 'fn stash(out: &mut &mut i64) { let mut x: i64 = 42; *out = &mut x; } fn main() { let mut a: i64 = 1; let mut r = &mut a; stash(&mut r); println!("{}", *r); }'
refused "a local stored through a reference in the same function" 'struct P { p: &i64 } fn main() { let a: i64 = 5; let mut h = P { p: &a }; let r = &mut h; if a > 1 { let x: i64 = 42; r.p = &x; } println!("{}", *h.p); }'
refused "push through *p while an element is lent" 'fn main() { let mut v: Vec<i64> = vec![10]; let p = &mut v; let q = &(*p)[0]; (*p).push(1); println!("{}", *q); }'
refused "assignment through *p while it is lent" 'fn main() { let mut x: i64 = 1; let p = &mut x; let q = &*p; *p = 99; println!("{}", *q); }'
refused "a field changed through *p while it is lent" 'fn main() { let mut l = L { n: 1 }; let p = &mut l; let q = &(*p).n; (*p).n = 99; println!("{}", *q); }'
refused "push through a shared reference while an element is lent" 'struct S { v: Vec<i64> } fn f(s: &S) { let q = &s.v[0]; s.v.push(1); println!("{}", *q); } fn main() { let s = S { v: vec![10] }; f(&s); }' CL3008
refused "two &mut out of one shared struct" 'fn f(h: &H) { let a = &mut *h.r; let b = &mut *h.r; a.n = 1; b.n = 2; } fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; f(&h); }' CL3008
refused "one &mut field read out twice" 'fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; let t = &h; let a = t.r; let b = t.r; a.n = 1; b.n = 2; }' CL3008
refused "an element of what a call returned" 'fn all(v: &Vec<i64>) -> &Vec<i64> { v } fn main() { let mut v: Vec<i64> = vec![10]; let q = &all(&v)[0]; v.push(1); println!("{}", *q); }'
refused "a reference read out of a vector" 'fn main() { let a: i64 = 1; let mut b: i64 = 2; let v = vec![&a, &b]; let r = &v; let x = r[1]; b = 7; println!("{}", *x); }'
# A value read out of a container is a copy: the container is free again.
prints "a number read through a reference" 'fn main() { let mut v: Vec<i64> = vec![10, 20]; let r = &v; let x: i64 = r[0]; v.push(30); println!("{} {}", x, v.len()); }' "10 3"
prints "an element of a vector without a stated type" 'fn main() { let mut v = vec![10, 20]; let r = &v; let x = r[0]; v.push(30); println!("{} {}", x, v.len()); }' "10 3"
prints "a string read out of a vector that is then emptied" 'fn main() { let mut v: Vec<Boxed> = vec![Boxed { s: String::from("a longer text") }]; let r = &v; let x = r[0].s; v.clear(); let y = String::from("zzzzzzzzzzzzz"); println!("{} {}", x, y); }' "a longer text zzzzzzzzzzzzz"
prints "a map keeps its own copy of a key" 'fn main() { let mut m = Map::new(); let mut s = String::from("a"); m.insert(&s, 1); s.push_str("b"); println!("{} {} {}", s, m.len(), m.contains_key("a")); }' "ab 1 true"
prints "writes through *p, one after another" 'fn f(v: &mut Vec<i64>) { v.push(1); (*v)[0] += 1; *v = vec![7]; (*v).push(8); } fn main() { let mut v: Vec<i64> = Vec::new(); f(&mut v); println!("{} {}", v.len(), v[0]); }' "2 7"
refused "a parameter handed on to a function that stores in it" 'fn put(w: &mut Vec<&i64>, r: &i64) { w.push(r); } fn f(w: &mut Vec<&i64>) { let x: i64 = 1; put(w, &x); } fn main() { let mut w: Vec<&i64> = Vec::new(); f(&mut w); println!("{}", *w[0]); }'
prints "a parameter handed on with something that lives long enough" 'fn put(w: &mut Vec<&i64>, r: &i64) { w.push(r); } fn f(w: &mut Vec<&i64>, r: &i64) { put(w, r); } fn main() { let x: i64 = 6; let mut w: Vec<&i64> = Vec::new(); f(&mut w, &x); println!("{}", *w[0]); }' 6
# What a library method takes out of a value is still lent from wherever it was.
two='fn set(a: &mut i64, b: &mut i64) { *a = 10; *b = 20; }'
refused "a local through Some and unwrap" 'fn get() -> &i64 { let x: i64 = 42; let o = Some(&x); o.unwrap() } fn main() { println!("{}", *get()); }'
refused "a local through a vector and pop" 'fn get() -> &i64 { let x: i64 = 42; let v = vec![&x]; v.pop().unwrap() } fn main() { println!("{}", *get()); }'
refused "an unwrapped &mut beside a new one" "$two fn main() { let mut x: i64 = 0; let o = Some(&mut x); let y = o.unwrap(); set(y, &mut x); }"
refused "an unwrapped &mut passed twice" "$two fn main() { let mut x: i64 = 0; let o = Some(&mut x); let r = o.unwrap(); set(r, r); }"
refused "one &mut unwrapped twice" "$two fn main() { let mut x: i64 = 0; let o = Some(&mut x); let a = o.unwrap(); let b = o.unwrap(); set(a, b); }"
refused "a popped &mut beside a new one" "$two fn main() { let mut x: i64 = 0; let mut v: Vec<&mut i64> = Vec::new(); v.push(&mut x); let r = v.pop().unwrap(); set(r, &mut x); }"
prints "a number unwrapped from a vector that then grows" 'fn main() { let mut v: Vec<i64> = vec![1, 2]; let x = v.pop().unwrap(); v.push(3); println!("{} {}", x, v.len()); }' "2 2"
prints "a string joined from references" 'fn main() { let mut s = String::from("a"); let t = String::from("b"); let v = vec![&s, &t]; let j = v.join("-"); s.push_str("c"); println!("{} {}", j, s); }' "a-b ac"
refused "a store through what a call returned" 'struct P { p: &i64 } fn at(h: &mut P) -> &mut P { h } fn stash(h: &mut P) { let x: i64 = 42; at(h).p = &x; } fn main() { let a: i64 = 1; let mut h = P { p: &a }; stash(&mut h); println!("{}", *h.p); }'
refused "a store through * of what a call returned" 'fn at(h: &mut &i64) -> &mut &i64 { h } fn stash(h: &mut &i64) { let x: i64 = 42; *at(h) = &x; } fn main() { let a: i64 = 1; let mut h = &a; stash(&mut h); println!("{}", *h); }'
# Whether a function keeps an argument is read from its body, and from those it calls.
prints "an argument that is only read" 'struct P { p: &i64 } impl P { fn add(&mut self, n: &i64) -> i64 { *self.p + *n } } fn sum(h: &mut P, n: &i64) -> i64 { h.add(n) } fn outer(h: &mut P) -> i64 { let y: i64 = 7; sum(h, &y) + h.add(&y) } fn main() { let x: i64 = 5; let mut h = P { p: &x }; println!("{}", outer(&mut h)); }' 24
refused "an argument kept three calls down" 'struct P { p: &i64 } impl P { fn keep(&mut self, n: &i64) { self.p = n; } } fn c(h: &mut P, n: &i64) { h.keep(n); } fn b(h: &mut P, n: &i64) { c(h, n); } fn outer(h: &mut P) { let y: i64 = 7; b(h, &y); } fn main() { let x: i64 = 5; let mut h = P { p: &x }; outer(&mut h); println!("{}", *h.p); }'
refused "an argument kept by functions that call each other" 'struct P { p: &i64 } fn a(h: &mut P, n: &i64, k: i64) { if k > 0 { b(h, n, k - 1); } } fn b(h: &mut P, n: &i64, k: i64) { if k > 0 { a(h, n, k - 1); } else { h.p = n; } } fn outer(h: &mut P) { let y: i64 = 7; a(h, &y, 3); } fn main() { let x: i64 = 5; let mut h = P { p: &x }; outer(&mut h); println!("{}", *h.p); }'
prints "a &mut variable lent to a function that reads" 'fn show(x: &i64) -> i64 { *x } fn main() { let mut n: i64 = 7; let r = &mut n; let a = show(r); *r = 9; println!("{} {}", a, show(r)); }' "7 9"
refused "a &mut variable written while such a loan is held" 'fn same(x: &i64) -> &i64 { x } fn main() { let mut n: i64 = 7; let r = &mut n; let a = same(r); *r = 9; println!("{}", *a); }'
# A method is the receiver type'"'"'s own, whatever other types call theirs.
refused "push while an element is lent, another type having a push" 'struct M { n: i64 } impl M { fn push(&self, z: i64) {} } fn main() { let mut v = vec![1, 2]; let r = &v[0]; v.push(3); println!("{}", *r); }'
prints "len of a vector, another type having a consuming len" 'struct M { n: i64 } impl M { fn len(self) -> usize { 5 } } fn main() { let v = vec![1, 2]; println!("{} {}", v.len(), v.len()); }' "2 2"
# An element's type is only known when code is generated; a reference to one still has to be of the right type.
prints "a reference to an element, its type written out" 'fn set(n: &mut i64) { *n = 5; } fn main() { let mut v: Vec<i64> = vec![1, 2]; set(&mut v[1]); let r: &i64 = &v[1]; let w: Vec<Vec<i64>> = vec![vec![7]]; let s: &Vec<i64> = &w[0]; println!("{} {}", *r, s[0]); }' "5 7"
mistyped() {
  program "$2"
  if "$clack" build -o "$tmp/p" "$tmp/p.cl" > "$tmp/out" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q 'type mismatch' "$tmp/out"; then echo "ok   $1"; else echo "FAIL $1: $(head -1 "$tmp/out")"; bad=1; fi
}
mistyped "an element of another type passed by reference" 'fn f(s: &String) -> usize { s.len() } fn main() { let v: Vec<i64> = vec![1]; println!("{}", f(&v[0])); }'
mistyped "an element of a narrower type passed by reference" 'fn f(n: &mut i32) { *n = 5; } fn main() { let mut v: Vec<i64> = vec![1]; f(&mut v[0]); println!("{}", v[0]); }'
mistyped "an inner vector of another type" 'fn f(s: &Vec<String>) -> usize { s[0].len() } fn main() { let v: Vec<Vec<i64>> = vec![vec![1]]; println!("{}", f(&v[0])); }'
refused "a &mut to an element that is a shared reference" 'fn f(v: &mut i64) { *v = 42; } fn main() { let x: i64 = 12; let mut v: Vec<&i64> = vec![&x]; f(&mut v[0]); println!("{}", x); }' CL3008
mistyped "a &mut to an element where a &mut to a reference is due" 'fn f(v: &mut &i64, w: &i64) { *v = w; } fn main() { let x: i64 = 12; let mut v: Vec<i64> = vec![42]; f(&mut v[0], &x); println!("{}", v[0]); }'
mistyped "an inner vector of a type with _ in its name" 'struct My_Item { n: i64, m: i64 } fn f(v: &mut Vec<My_Item>) { v[0].m = 55; } fn main() { let mut v: Vec<Vec<i64>> = vec![vec![42, 111]]; f(&mut v[0]); println!("{}", v[0][1]); }'
common=''
# What a container holds is followed by its whole type: a value that cannot hold a reference is free, one that can is not.
refused "a store through a &mut taken out of an Option" 'struct H { p: &i64 } fn set(h: &mut H, r: &i64) { h.p = r; } fn main() { let a: i64 = 1; let mut h = H { p: &a }; { let x: i64 = 2; let o = Some(&mut h); let r = o.unwrap(); set(r, &x); } println!("{}", *h.p); }'
refused "a store through a &mut matched out of an Option" 'struct H { p: &i64 } fn set(h: &mut H, r: &i64) { h.p = r; } fn main() { let a: i64 = 1; let mut h = H { p: &a }; { let x: i64 = 2; let o = Some(&mut h); match o { Some(r) => { set(r, &x); } None => {} } } println!("{}", *h.p); }'
refused "a reference in a tuple" 'fn main() { let mut x: i64 = 1; let t = (&x, 2); x = 5; println!("{}", *t.0); }'
refused "a reference matched out of a tuple" 'fn main() { let mut x: i64 = 1; let t = (&x, 2); match t { (a, b) => { x = 5; println!("{} {}", *a, b); } } }'
refused "a reference matched out of an enum" 'enum E { A(&i64), B { q: &i64 }, C } fn main() { let mut x: i64 = 1; let e = E::A(&x); match e { E::A(r) => { x = 5; println!("{}", *r); } _ => {} } }'
refused "a struct read out of a vector" 'struct H { p: &i64 } fn main() { let mut x: i64 = 1; let v = vec![H { p: &x }]; let h = v[0]; x = 5; println!("{}", *h.p); }'
refused "what pop hands out" 'fn main() { let mut x: i64 = 1; let mut v = vec![&x]; let r = v.pop().unwrap(); x = 5; println!("{}", *r); }'
refused "a clone of a vector of references" 'fn main() { let mut x: i64 = 1; let v = vec![&x]; let w = v.clone(); x = 5; println!("{}", *w[0]); }'
refused "what a Result hands out" 'fn g(p: &i64) -> Result<&i64, String> { Ok(p) } fn main() { let mut x: i64 = 1; let r = g(&x); let q = r.unwrap(); x = 5; println!("{}", *q); }'
refused "an Option read out of a vector" 'fn main() { let mut x: i64 = 1; let v = vec![Some(&x)]; let r = v[0].unwrap(); x = 5; println!("{}", *r); }'
refused "a vector of _" 'fn main() { let mut x: i64 = 1; let mut v: Vec<_> = Vec::new(); v.push(&x); let r = v[0]; x = 5; println!("{}", *r); }'
refused "a vector with no stated type" 'fn main() { let mut x: i64 = 1; let mut v = Vec::new(); v.push(&x); let r = v[0]; x = 5; println!("{}", *r); }'
refused "an Option from an if" 'fn main() { let mut x: i64 = 1; let o = if x > 0 { Some(&x) } else { None }; x = 5; println!("{}", *o.unwrap()); }'
refused "the error side of a Result" 'fn main() { let mut x: i64 = 1; let o: Result<i64, &i64> = if x > 9 { Ok(5) } else { Err(&x) }; x = 5; match o { Ok(a) => { println!("{}", a); } Err(b) => { println!("{}", *b); } } }'
refused "an argument kept by a recursive function" 'fn walk(w: &mut Vec<&i64>, r: &i64, n: i64) { if n == 0 { w.push(r); return; } walk(w, r, n - 1); } fn main() { let a: i64 = 1; let mut w: Vec<&i64> = vec![&a]; { let x: i64 = 2; walk(&mut w, &x, 3); } println!("{}", *w[1]); }'
refused "an argument kept by the second of two functions" 'fn ev(w: &mut Vec<&i64>, r: &i64, n: i64) { if n == 0 { return; } od(w, r, n - 1); } fn od(w: &mut Vec<&i64>, r: &i64, n: i64) { if n == 0 { w.push(r); return; } ev(w, r, n - 1); } fn main() { let a: i64 = 1; let mut w: Vec<&i64> = vec![&a]; { let x: i64 = 2; ev(&mut w, &x, 3); } println!("{}", w.len()); println!("{}", *w[0]); }'
refused "an argument kept in a circle of three" 'fn put(w: &mut Vec<&i64>, r: &i64) { w.push(r); } fn aa(w: &mut Vec<&i64>, r: &i64, n: i64) { if n > 9 { bb(w, r, n - 1); } } fn bb(w: &mut Vec<&i64>, r: &i64, n: i64) { aa(w, r, n); cc(w, r, n); } fn cc(w: &mut Vec<&i64>, r: &i64, n: i64) { if n > 5 { aa(w, r, n - 1); } else { put(w, r); } } fn main() { let a: i64 = 1; let mut w: Vec<&i64> = vec![&a]; { let x: i64 = 2; aa(&mut w, &x, 12); } println!("{}", w.len()); println!("{}", *w[0]); }'
refused "a local kept by a recursive function" 'fn walk(w: &mut Vec<&i64>, r: &i64, n: i64) { if n == 0 { w.push(r); return; } let k: i64 = n; walk(w, &k, n - 1); } fn main() { let a: i64 = 1; let mut w: Vec<&i64> = vec![&a]; walk(&mut w, &a, 3); println!("{}", w.len()); }'
refused "push onto the vector a loop runs over" 'fn main() { let mut v: Vec<String> = vec!["aa".to_string()]; for s in v { v.push("b".to_string()); println!("{}", s); } }'
refused "assignment to the vector a loop runs over" 'fn main() { let mut v: Vec<String> = vec!["aa".to_string()]; for s in v { v = Vec::new(); println!("{}", s); } }'
refused "two &mut of one &mut out of an Option" 'fn two(a: &mut i64, b: &mut i64) { *a = 1; *b = 2; } fn main() { let mut x: i64 = 0; let o = Some(&mut x); let r = o.unwrap(); let a = &mut *r; let b = &mut *r; two(a, b); }'
refused "a local returned in an Option" 'fn f() -> Option<&i64> { let x: i64 = 5; Some(&x) } fn main() { println!("{}", *f().unwrap()); }'
refused "a local returned in a tuple" 'fn f() -> (i64, &i64) { let x: i64 = 5; (1, &x) } fn main() { println!("{}", *f().1); }'
refused "what a function returning Self keeps" 'struct H { p: &i64 } impl H { fn mk(p: &i64) -> Self { H { p: p } } } fn main() { let mut x: i64 = 1; let h = H::mk(&x); x = 5; println!("{}", *h.p); }'
refused "what a function returning Option<Self> keeps" 'struct H { p: &i64 } impl H { fn mk(p: &i64) -> Option<Self> { Some(H { p: p }) } } fn main() { let mut x: i64 = 1; let h = H::mk(&x).unwrap(); x = 5; println!("{}", *h.p); }'
refused "what a method returning Self keeps" 'struct H { p: &i64 } impl H { fn keep(&self) -> Self { H { p: self.p } } } fn main() { let mut x: i64 = 1; let h = H { p: &x }; let g = h.keep(); x = 5; println!("{}", *g.p); }'
refused "what a method returning Option<Self> keeps" 'struct H { p: &i64 } impl H { fn keep(&self) -> Option<Self> { Some(H { p: self.p }) } } fn main() { let mut x: i64 = 1; let h = H { p: &x }; let g = h.keep().unwrap(); x = 5; println!("{}", *g.p); }'
refused "what a function returning Vec<Self> keeps" 'struct H { p: &i64 } impl H { fn mk(p: &i64) -> Vec<Self> { vec![H { p: p }] } } fn main() { let mut x: i64 = 1; let h = H::mk(&x); x = 5; println!("{}", *h[0].p); }'
refused "what a function of a type returns" 'struct S { x: i64, name: String } impl S { fn pick(a: &i64) -> &i64 { a } } fn main() { let mut x: i64 = 1; let r = S::pick(&x); x = 5; println!("{}", *r); }'
refused "an Option a function of a type returns" 'struct S { x: i64, name: String } impl S { fn pick(a: &i64) -> Option<&i64> { Some(a) } } fn main() { let mut x: i64 = 1; let r = S::pick(&x); x = 5; println!("{}", *r.unwrap()); }'
refused "a reference kept from a loop" 'fn main() { let mut x: i64 = 1; let v = vec![&x]; let mut last = v[0]; for p in v { last = p; } x = 5; println!("{}", *last); }'
refused "a struct kept from a loop" 'struct H { p: &i64 } fn main() { let mut x: i64 = 1; let v = vec![H { p: &x }]; let mut last = H { p: v[0].p }; for h in v.iter() { last = H { p: h.p }; } x = 5; println!("{}", *last.p); }'
refused "an element of a cleared vector" 'fn main() { let mut v = vec!["aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa".to_string()]; let r = &v[0]; v.clear(); println!("{}", r); }'
refused "a reference out of a map" 'fn main() { let mut x: i64 = 1; let mut m: Map<String, &i64> = Map::new(); m.insert("a".to_string(), &x); let r = m.get("a").unwrap(); x = 5; println!("{}", *r); }'
refused "a reference matched out of a named field" 'enum E { A(&i64), B { q: &i64 }, C } fn main() { let mut x: i64 = 1; let e = E::B { q: &x }; match e { E::B { q } => { x = 5; println!("{}", *q); } _ => {} } }'
refused "what ? hands out" 'fn g(p: &i64) -> Option<&i64> { Some(p) } fn f() -> Option<i64> { let mut x: i64 = 1; let q = g(&x)?; x = 5; Some(*q) } fn main() { println!("{}", f().unwrap()); }'
prints "a number read through an Option" 'fn f() -> i64 { let x: i64 = 42; let o = Some(&x); *o.unwrap() } fn main() { println!("{}", f()); }' '42'
prints "a number read through get" 'fn main() { let mut x: i64 = 1; let v = vec![&x]; let y = *v.get(0).unwrap(); x = 5; println!("{} {}", x, y); }' '5 1'
prints "a number read through pop" 'fn main() { let mut x: i64 = 1; let mut v = vec![&x]; let y = *v.pop().unwrap(); x = 5; println!("{} {}", x, y); }' '5 1'
prints "a number read through unwrap_or" 'fn f() -> i64 { let x: i64 = 1; let y: i64 = 2; let o = Some(&x); *o.unwrap_or(&y) } fn main() { println!("{}", f()); }' '1'
prints "a number read through a map" 'fn f() -> i64 { let x: i64 = 7; let mut m: Map<String, &i64> = Map::new(); m.insert("a".to_string(), &x); *m.get("a").unwrap() } fn main() { println!("{}", f()); }' '7'
prints "a field read through an Option" 'struct S { x: i64, name: String } fn f() -> i64 { let s = S { x: 4, name: "n".to_string() }; let o = Some(&s); o.unwrap().x } fn main() { println!("{}", f()); }' '4'
prints "a clone of a field read through a vector" 'struct S { x: i64, name: String } fn f() -> String { let s = S { x: 4, name: "n".to_string() }; let v = vec![&s]; v[0].name.clone() } fn main() { println!("{}", f()); }' 'n'
prints "a number kept from a loop" 'fn main() { let mut x: i64 = 1; let v = vec![&x]; let mut last = 0; for p in v { last = *p; } x = 5; println!("{} {}", x, last); }' '5 1'
prints "a number read in a match" 'fn main() { let mut x: i64 = 42; let o = Some(&x); let y = match o { Some(r) => *r, None => 0 }; x = 99; println!("{} {}", x, y); }' '99 42'
prints "a number read out of an enum" 'enum E { A(&i64), B { q: &i64 }, C } fn main() { let mut x: i64 = 1; let e = E::A(&x); let y = match e { E::A(r) => *r, E::B { q } => *q, E::C => 0 }; x = 5; println!("{} {}", x, y); }' '5 1'
prints "a recursive function with a local argument" 'struct C { src: &String, total: i64 } fn walk(c: &mut C, n: &i64) { if *n <= 0 { return; } c.total += (c.src.len() as i64) + *n; let next: i64 = *n - 1; walk(c, &next); } fn main() { let s = "abc".to_string(); let mut c = C { src: &s, total: 0 }; let k: i64 = 3; walk(&mut c, &k); println!("{}", c.total); }' '15'
prints "two functions that call each other, with local arguments" 'struct C { base: &i64, sum: i64 } fn ev(c: &mut C, n: &i64) { if *n <= 0 { return; } c.sum += *c.base; let m: i64 = *n - 1; od(c, &m); } fn od(c: &mut C, n: &i64) { if *n <= 0 { return; } c.sum += 1; let m: i64 = *n - 1; ev(c, &m); } fn main() { let b: i64 = 10; let mut c = C { base: &b, sum: 0 }; let k: i64 = 4; ev(&mut c, &k); println!("{}", c.sum); }' '22'
prints "Self without references" 'struct S { x: i64, name: String } impl S { fn mk(n: &i64) -> Self { S { x: *n, name: String::new() } } fn next(&self) -> Option<Self> { Some(S { x: self.x + 1, name: self.name.clone() }) } } fn main() { let mut n: i64 = 1; let mut s = S::mk(&n); n = 5; let t = s.next().unwrap(); s.x = 9; println!("{} {} {}", n, s.x, t.x); }' '5 9 2'
prints "a vector read while a loop runs over it" 'fn main() { let v = vec![1, 2, 3]; let mut t: i64 = 0; for x in v { t += x * (v.len() as i64); } println!("{} {}", t, v.len()); }' '18 3'
prints "a vector returned out of its loop" 'fn pick(v: Vec<i64>) -> Vec<i64> { for x in v { if x == 2 { return v; } } Vec::new() } fn main() { println!("{}", pick(vec![1, 2, 3]).len()); }' '3'
prints "a vector given away out of its loop" 'fn eat(v: Vec<i64>) -> usize { v.len() } fn main() { let v = vec![1, 2, 3]; let mut n: usize = 0; for x in v { if x == 2 { n = eat(v); break; } } println!("{}", n); }' '3'
prints "a vector changed after its loop" 'fn main() { let mut v = vec!["a".to_string(), "ccc".to_string(), "bb".to_string()]; let mut best = String::new(); for s in v.iter() { if s.len() > best.len() { best = s.clone(); } } v.push(best); println!("{} {}", v.len(), v[3]); }' '4 ccc'
prints "another field changed in a loop" 'struct T { items: Vec<i64>, sum: i64 } impl T { fn go(&mut self) { for x in self.items { self.sum += x; } } } fn main() { let mut t = T { items: vec![1, 2], sum: 0 }; t.go(); println!("{}", t.sum); }' '3'
prints "a number read out of a tuple" 'fn main() { let mut x: i64 = 1; let t = (&x, 2); let y = *t.0; x = 5; println!("{} {}", x, y); }' '5 1'
prints "a number read through a Result" 'fn g(p: &i64) -> Result<&i64, String> { Ok(p) } fn main() { let mut x: i64 = 1; let y = *g(&x).unwrap(); x = 5; println!("{} {}", x, y); }' '5 1'
prints "a length read through a vector of vectors" 'fn main() { let mut a = vec![1, 2]; let all = vec![&a]; let n = all[0].len(); a.push(3); println!("{} {}", n, a.len()); }' '2 3'
refused "a moved &mut out of an Option" 'fn main() { let mut n: i64 = 3; let q = Some(&mut n); let a = q.unwrap(); let b = a; println!("{} {}", *b, *a); }'
refused "a moved &mut out of a match" 'fn main() { let mut n: i64 = 3; match Some(&mut n) { Some(a) => { let b = a; println!("{} {}", *b, *a); } None => {} } }'
refused "a moved &mut out of a loop" 'fn main() { let mut n: i64 = 3; let v = vec![&mut n]; for a in v { let b = a; println!("{} {}", *b, *a); } }'
refused "a moved &mut out of a tuple" 'fn main() { let mut n: i64 = 3; let t = (&mut n, 1); let a = t.0; let b = a; println!("{} {}", *b, *a); }'
refused "a moved String out of an Option" 'fn main() { let q = Some("x".to_string()); let a = q.unwrap(); let b = a; println!("{} {}", a, b); }'
refused "one &mut out of an Option given twice" 'fn two(a: &mut i64, b: &mut i64) { *a += 1; *b += 1; } fn main() { let mut n: i64 = 3; let q = Some(&mut n); let a = q.unwrap(); two(a, a); }'
refused "one &mut element given twice" 'fn two(a: &mut i64, b: &mut i64) { *a += 1; *b += 1; } fn main() { let mut n: i64 = 3; let v = vec![&mut n]; two(v[0], v[0]); }'
prints "a &mut out of an Option lent twice in turn" 'fn one(a: &mut i64) { *a += 1; } fn main() { let mut n: i64 = 3; { let q = Some(&mut n); let a = q.unwrap(); one(a); one(a); } println!("{}", n); }' '5'
prints "a &mut in a vector" 'fn one(a: &mut i64) { *a += 1; } fn main() { let mut n: i64 = 3; { let v = vec![&mut n]; one(v[0]); one(v[0]); } println!("{}", n); }' '5'
prints "a &mut in an array" 'fn one(a: &mut i64) { *a += 1; } fn main() { let mut n: i64 = 3; { let v = [&mut n]; one(v[0]); } println!("{}", n); }' '4'
prints "&mut in a tuple" 'fn one(a: &mut i64) { *a += 1; } fn main() { let mut n: i64 = 3; let mut s = "ab".to_string(); { let t = (&mut n, &mut s); one(t.0); t.1.push_str("!"); } println!("{} {}", n, s); }' '4 ab!'
prints "&mut in a tuple in a tuple" 'fn one(a: &mut i64) { *a += 1; } fn main() { let mut n: i64 = 3; { let t = ((&mut n, 1), 2); one((t.0).0); } println!("{}", n); }' '4'
prints "&mut String in a vector" 'fn main() { let mut s = "ab".to_string(); { let v = vec![&mut s]; for x in v { x.push_str("!"); } } println!("{}", s); }' 'ab!'
prints "&mut Vec in a vector" 'fn main() { let mut v = vec![1]; { let w = vec![&mut v]; for x in w { x.push(4); } } println!("{}", v.len()); }' '2'
prints "copied Options" 'fn main() { let q: Option<i64> = Some(3); let v = vec![q]; let a = v[0]; let b = a; println!("{} {}", a.unwrap(), b.unwrap()); }' '3 3'
refused "a local kept in a type of another module" 'mod a { pub struct Hold { pub p: &i64 } } fn f() -> a::Hold { let x: i64 = 42; let h: a::Hold = a::Hold { p: &x }; h } fn main() { println!("{}", *f().p); }'
refused "a &mut kept in a type of another module" 'mod a { pub struct Hold { pub p: &mut i64 } } fn main() { let mut x: i64 = 42; let h: a::Hold = a::Hold { p: &mut x }; x = 99; *h.p = 100; println!("{}", x); }'
refused "a reference kept in a type under another name" 'struct Hold { p: &i64 } type A = Hold; fn main() { let mut x: i64 = 42; let h: A = Hold { p: &x }; x = 99; println!("{}", *h.p); }'
refused "what a field of a parameter refers to" 'struct Hold { p: &i64 } fn cp(d: &mut Hold, s: &Hold) { d.p = s.p; } fn go(d: &mut Hold) { let b: i64 = 5; let s = Hold { p: &b }; cp(d, &s); } fn main() { let a: i64 = 1; let mut d = Hold { p: &a }; go(&mut d); println!("{}", *d.p); }'
refused "what a field behind an Option refers to" 'struct Hold { p: &i64 } fn cp(d: &mut Hold, s: Option<&Hold>) { let r = s.unwrap(); d.p = r.p; } fn go(d: &mut Hold) { let b: i64 = 5; let s = Hold { p: &b }; cp(d, Some(&s)); } fn main() { let a: i64 = 1; let mut d = Hold { p: &a }; go(&mut d); println!("{}", *d.p); }'
refused "what an element of a parameter refers to" 'fn cp(d: &mut Vec<&i64>, s: &Vec<&i64>) { d.push(s[0]); } fn main() { let a: i64 = 1; let mut d = vec![&a]; { let b: i64 = 2; let s = vec![&b]; cp(&mut d, &s); } println!("{}", *d[1]); }'
refused "what a loop over a parameter refers to" 'struct Hold { p: &i64 } fn cp(d: &mut Hold, s: &Vec<&Hold>) { for r in s { d.p = r.p; } } fn go(d: &mut Hold) { let b: i64 = 5; let h = Hold { p: &b }; let v = vec![&h]; cp(d, &v); } fn main() { let a: i64 = 1; let mut d = Hold { p: &a }; go(&mut d); println!("{}", *d.p); }'
refused "two references swapped by a function" 'fn sw(a: &mut &i64, b: &mut &i64) { let t = *a; *a = *b; *b = t; } fn main() { let x: i64 = 1; let mut p = &x; { let y: i64 = 2; let mut q = &y; sw(&mut p, &mut q); } println!("{}", *p); }'
refused "what three references deep is" 'fn cp(d: &mut Vec<&i64>, s: &Vec<&Vec<&i64>>) { let v = s[0]; d.push(v[0]); } fn main() { let a: i64 = 1; let mut d = vec![&a]; { let b: i64 = 2; let v = vec![&b]; let s = vec![&v]; cp(&mut d, &s); } println!("{}", *d[1]); }'
prints "? on an Option of a reference to a local" 'fn g(p: &i64) -> Option<&i64> { Some(p) } fn f() -> Option<i64> { let mut x: i64 = 42; let v = *g(&x)?; x = 99; Some(v + x) } fn main() { println!("{}", f().unwrap()); }' '141'
prints "? on a Result of a reference to a local" 'fn g(p: &String) -> Result<&String, String> { Ok(p) } fn f() -> Result<usize, String> { let s = "hello".to_string(); let n = g(&s)?.len(); Ok(n) } fn main() { println!("{}", f().unwrap()); }' '5'
prints "an element kept from a vector that is gone" 'fn cp(d: &mut Vec<&i64>, s: &Vec<&i64>) { d.push(s[0]); } fn main() { let a: i64 = 1; let b: i64 = 2; let mut d = vec![&a]; { let mut s = vec![&b]; cp(&mut d, &s); s.push(&a); } println!("{} {}", *d[1], d.len()); }' '2 2'
prints "types by a path and by another name" 'mod a { pub struct Hold { pub n: i64 } impl Hold { pub fn new(n: i64) -> Hold { Hold { n: n } } } } type N = i64; type List = Vec<N>; fn f(h: crate::a::Hold, l: &mut List) -> a::Hold { l.push(h.n); h } fn main() { let mut l: List = Vec::new(); let h: a::Hold = f(a::Hold::new(3), &mut l); println!("{} {}", h.n, l.len()); }' '3 1'
prints "a loop over iter_mut that only reads" 'fn main() { let mut v: Vec<i64> = vec![1, 2, 3]; let mut s: i64 = 0; for x in v.iter_mut() { s += x; } println!("{}", s); }' '6'
# A function that takes many references is checked in time.
many=$(for i in $(seq 1 800); do printf 'let x%d: i64 = %d; ' "$i" "$i"; done; printf 'let mut v: Vec<&i64> = Vec::new(); '; for i in $(seq 1 800); do printf 'v.push(&x%d); ' "$i"; done)
SECONDS=0
prints "eight hundred references in one vector" "fn main() { $many println!(\"{}\", v.len()); }" 800
if [ "$SECONDS" -gt 10 ]; then echo "FAIL eight hundred references took $SECONDS s"; bad=1; fi
exit "$bad"
