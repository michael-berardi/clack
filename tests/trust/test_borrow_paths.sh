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
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tail -1)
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
exit "$bad"
