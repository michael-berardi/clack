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
refused() {
  program "$2"
  if "$clack" check "$tmp/p.cl" > "$tmp/out" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q 'CL400[345]' "$tmp/out"; then echo "ok   $1"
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
refused "push through a shared reference while an element is lent" 'struct S { v: Vec<i64> } fn f(s: &S) { let q = &s.v[0]; s.v.push(1); println!("{}", *q); } fn main() { let s = S { v: vec![10] }; f(&s); }'
refused "two &mut out of one shared struct" 'fn f(h: &H) { let a = &mut *h.r; let b = &mut *h.r; a.n = 1; b.n = 2; } fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; f(&h); }'
refused "one &mut field read out twice" 'fn main() { let mut l = L { n: 0 }; let h = H { r: &mut l }; let t = &h; let a = t.r; let b = t.r; a.n = 1; b.n = 2; }'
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
mistyped "a &mut to an element that is a shared reference" 'fn f(v: &mut i64) { *v = 42; } fn main() { let x: i64 = 12; let mut v: Vec<&i64> = vec![&x]; f(&mut v[0]); println!("{}", x); }'
mistyped "a &mut to an element where a &mut to a reference is due" 'fn f(v: &mut &i64, w: &i64) { *v = w; } fn main() { let x: i64 = 12; let mut v: Vec<i64> = vec![42]; f(&mut v[0], &x); println!("{}", v[0]); }'
mistyped "an inner vector of a type with _ in its name" 'struct My_Item { n: i64, m: i64 } fn f(v: &mut Vec<My_Item>) { v[0].m = 55; } fn main() { let mut v: Vec<Vec<i64>> = vec![vec![42, 111]]; f(&mut v[0]); println!("{}", v[0][1]); }'
exit "$bad"
