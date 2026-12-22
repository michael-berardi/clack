#!/usr/bin/env bash
# Two fields of one thing are two places, and what a method or an iterator returns still belongs to what it came from.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-fields.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
"$clack" build -o "$tmp/fields" "$root/tests/trust/fields.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
"$tmp/fields" | diff "$root/tests/trust/fields.txt" - && echo "ok   fields: every line as from rustc"
types='struct I { p: i64, q: i64 }
struct S { n: i64, k: i64, v: Vec<i64>, i: I }
struct N { a: i64, b: i64, kids: Vec<N> }
struct M { a: &mut i64, b: &mut i64 }
struct R { a: &i64, b: &i64 }
fn two(a: &mut i64, b: &mut i64) { *a += 1; *b += 2; }
fn swapped(r: &mut R) { let t = r.a; r.a = r.b; r.b = t; }
fn kid(n: &mut N) -> &mut N { &mut n.kids[0] }
fn same(n: &mut N) -> &mut N { n }
fn inner(s: &mut S) -> &mut I { &mut s.i }
fn made() -> S { S { n: 1, k: 2, v: vec![1, 2, 3], i: I { p: 5, q: 6 } } }
impl I { fn first(&mut self) -> &mut i64 { &mut self.p } fn second(&self) -> &i64 { &self.q } fn from(&self, o: &mut i64) { *o = self.p; } }
impl S { fn list(&mut self) -> &mut Vec<i64> { &mut self.v } fn seen(&self) -> &Vec<i64> { &self.v } fn me(&mut self) -> &mut S { self } }'
refused() {  # what, error, body of main, other functions
  printf '%s\n%s\nfn main() { %s }\n' "$types" "${4:-}" "$3" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1 || ! grep -q "$2" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; else echo "ok   $1"; fi
}
xy='let mut x = 1; let mut y = 2;'
n='let mut n = N { a: 1, b: 2, kids: vec![N { a: 3, b: 4, kids: vec![] }] };'
refused "one field twice" CL4004 'let mut s = made(); two(&mut s.n, &mut s.n);'
refused "one field of a struct of references twice" CL4004 "$xy let m = M { a: &mut x, b: &mut y }; two(m.a, m.a);"
refused "the same behind a parameter" CL4004 '' 'fn f(m: &mut M) { two(m.a, m.a); }'
refused "all of it while a field is lent" CL4004 'let mut s = made(); let q = &mut s.n; let t = s; *q = 1; println!("{}", t.k);'
refused "all of it through a &mut while a field is lent" CL4004 'let mut s = made(); let r = &mut s; let q = &mut r.n; let z = &mut *r; *q = 1; z.k = 3;'
refused "a field of what a function found somewhere inside" CL4004 "$n let k = kid(&mut n); let q = &mut k.a; n.kids = vec![]; *q = 5;"
refused "a field of what a function returned" CL4004 "$n let k = same(&mut n); let q = &mut k.a; n.a = 3; *q = 5;"
refused "what one field holds is lent" CL4004 "$xy let m = M { a: &mut x, b: &mut y }; let q = &mut *m.a; x = 4; *q = 5;"
refused "references exchanged by a function" CL4004 "$xy let mut r = R { a: &x, b: &y }; swapped(&mut r); let q = r.b; x = 5; println!(\"{}\", *q);"
refused "references exchanged in place" CL4004 "$xy let mut r = R { a: &x, b: &y }; let t = r.a; r.a = r.b; r.b = t; let q = r.b; x = 5; println!(\"{}\", *q);"
refused "references exchanged through a &mut" CL4004 "$xy let mut r = R { a: &x, b: &y }; let m = &mut r; let t = m.a; m.b = t; let q = r.b; x = 5; println!(\"{}\", *q);"
refused "the vector a loop goes over" CL4004 'let mut s = made(); for x in &mut s.v { s.v.push(*x); }'
refused "a method of a field, then that field" CL4004 'let mut s = made(); let r = s.i.first(); s.i.p = 5; *r = 1;'
refused "the same with a shared reference" CL4004 'let mut s = made(); let r = s.i.second(); s.i.q = 5; println!("{}", *r);'
refused "a method of a field that outlives it" CL4005 'let r = { let mut s = made(); s.i.first() }; *r = 1;'
refused "a method of an element, then the vector" CL4004 'let mut a = vec![I { p: 1, q: 2 }]; let r = a[0].first(); a.push(I { p: 1, q: 2 }); *r = 1;'
refused "a method called on (*p)" CL4004 'let mut s = made(); let p = &mut s; let r = (*p).seen(); p.v = vec![]; println!("{}", r[0]);'
refused "one method after another" CL4004 'let mut s = made(); let p = &mut s; let r = (*p).me().list(); p.v = vec![]; r.push(1);'
refused "a &mut from a method, and one from a function" CL4004 '' 'fn f(s: &mut S) { let r = (*s).list(); let i = inner(&mut *s); println!("{} {}", r[0], i.p); }'
refused "a method given a part of its own receiver" CL4004 'let mut s = made(); s.i.from(&mut s.i.p);'
refused "a loop over iter() of a field" CL4004 'let mut s = made(); for e in s.v.iter() { s.v.push(*e); }'
refused "a loop over iter() of an element" CL4004 'let mut a = vec![vec![1, 2], vec![3]]; for e in a[0].iter() { a.push(vec![*e]); }'
refused "a loop over a field itself" CL4004 'let mut s = made(); for e in s.v { s.v.push(e); }'
refused "a loop through a &mut" CL4004 'let mut s = made(); let r = &mut s; for e in (*r).v.iter() { r.v = vec![]; println!("{}", *e); }'
refused "an iterator kept, then a change" CL4004 'let mut v = vec![1, 2, 3]; let it = v.iter(); v.push(4); for e in it { println!("{}", *e); }'
hold='struct H { p: &i64 } struct W { h: &mut H } struct L { v: &mut Vec<&i64> } enum E { One(&mut H), Two }
fn put(d: &mut H, s: &i64) { d.p = s; }'
outlives() {  # a local is stored in what a `&mut` inside a parameter refers to
  refused "$1" CL4005 'let a = 1; let mut d = H { p: &a }; mk(&mut d); println!("{}", *d.p);' "$hold
fn keep(d: $2, s: &i64) { $3 }
fn mk(dst: &mut H) { let b = 7; keep($4, &b); }"
}
outlives "a local stored through an Option of a &mut" 'Option<&mut H>' 'match d { Some(h) => put(h, s), None => {} }' 'Some(dst)'
outlives "a local stored through a Result of a &mut" 'Result<&mut H, i64>' 'match d { Ok(h) => put(h, s), Err(e) => {} }' 'Ok(dst)'
outlives "a local stored through a vector of &mut" 'Vec<&mut H>' 'put(d[0], s);' 'vec![dst]'
outlives "a local stored through an array of &mut" '[&mut H; 1]' 'put(d[0], s);' '[dst]'
outlives "a local stored through a tuple with a &mut" '(&mut H, i64)' 'put(d.0, s);' '(dst, 1)'
outlives "a local stored through an enum with a &mut" 'E' 'match d { E::One(h) => put(h, s), E::Two => {} }' 'E::One(dst)'
outlives "a local stored through a struct with a &mut" 'W' 'd.h.p = s;' 'W { h: dst }'
refused "a change to what a field's &mut refers to" CL4004 'let mut s = made(); let h = G { s: &mut s }; let q = &mut h.s.n; s.n = 3; *q = 4;' 'struct G { s: &mut S }'
refused "one &mut repeated in a vector" CL4004 'let mut x = 1; let v = vec![&mut x; 2];'
refused "one &mut repeated in an array" CL4004 'let mut x = 1; let v = [&mut x; 2];'
refused "iter_mut() through a shared reference" CL3008 'let v = vec![1]; let mut r = &v; for x in r.iter_mut() { *x += 1; }'
refused "a loop over &mut of a shared reference" CL3008 'let v = vec![1]; let mut r = &v; for x in &mut r { *x += 1; }'
refused "a match on &mut of a shared reference" CL3008 'let o = Some(1); let mut r = &o; match &mut r { Some(x) => { *x += 1; }, None => {} }'
