#!/usr/bin/env bash
# There is only one of what holds a `&mut`: reading it out of a place takes it from there, whatever is written around the place, and nothing
# with a `&mut` in it is copied out of an element, or out of what is behind a reference. The refused programs read freed memory when they
# were accepted. The last check goes through the ways to do it in every combination, compared with rustc (gen_only_one.py): a part of them
# here, `gen_only_one.py build/clack --full` for all.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-one.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
if "${CC:-cc}" -fsanitize=address "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  real="${CC:-cc}"; printf '#!/bin/sh\nexec %s -fsanitize=address -fno-omit-frame-pointer "$@"\n' "$real" > "$tmp/cc"; chmod +x "$tmp/cc"
  case $(uname) in Darwin) export ASAN_OPTIONS=detect_stack_use_after_return=1;; *) export ASAN_OPTIONS=detect_stack_use_after_return=1:detect_leaks=0;; esac
else real="${CC:-cc}"; ln -s "$(command -v "$real")" "$tmp/cc"; fi
types='struct H { r: &mut Vec<i64>, n: i64 }
enum E { One(&mut Vec<i64>), Nil }
fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } }
fn show(h: &H) { println!("{} {}", h.n, h.r.len()); }'
refused() {  # what, error, program
  printf '%s\n%s\n' "$types" "$3" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q "$2" "$tmp/log"; then echo "ok   $1"; else echo "FAIL $1: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # what, output, program
  printf '%s\n%s\n' "$types" "$3" > "$tmp/p.cl"
  local got; got=$(CC="$tmp/cc" "$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$2 " ]; then echo "ok   $1"; else echo "FAIL $1: expected [$2], got [${got:0:300}]"; bad=1; fi
}
v='let mut v: Vec<i64> = vec![10, 20];'
# Out of what is behind a `&`, by a method, a `*`, a field or an index.
for how in 'o.unwrap()' 'o.expect("some")' '(*o).unwrap()' 'o.unwrap_or(d)'; do
  refused "$how on a & Option" CL3008 "fn get(o: &Option<&mut Vec<i64>>, d: &mut Vec<i64>) { let m = $how; wipe(m); } fn main() { $v let mut w: Vec<i64> = vec![1]; let o = Some(&mut v); let a = &o; get(&o, &mut w); println!(\"{}\", a.is_some()); }"
done
for how in 'let p = *r; wipe(p.0);' 'let p = r.0; wipe(p);' 'let p = { r.0 }; wipe(p);' 'let p = if r.1 > 0 { r.0 } else { r.0 }; wipe(p);' 'let q = (*r).0; wipe(q);' 'let l = vec![r.0]; wipe(l[0]);' 'wipe(r.0);' 'let p = r.clone(); wipe(p.0);'; do
  refused "a & tuple: $how" 'CL3008' "fn get(r: &(&mut Vec<i64>, i64)) { $how } fn main() { $v let t: (&mut Vec<i64>, i64) = (&mut v, 1); get(&t); }"
done
for how in 'list[0]' 'list.get(0).unwrap()' 'list.first().unwrap()' 'list.last().unwrap()'; do
  refused "$how, changed" 'CL[34]00[348]' "fn main() { $v let list: Vec<&mut Vec<i64>> = vec![&mut v]; let e = &list; let a = $how; a.clear(); println!(\"{}\", e.len()); }"
done
refused "a copy of a list of &mut" CL3008 "fn main() { $v let list: Vec<&mut Vec<i64>> = vec![&mut v]; let l2 = list.clone(); let a = &list[0]; wipe(l2[0]); println!(\"{}\", a.len()); }"
refused "into_iter on a & list of &mut" 'CL300[38]' "fn main() { $v let list: Vec<&mut Vec<i64>> = vec![&mut v]; let l = &list; for x in l.into_iter() { x.clear(); } }"
refused "iter on a &mut list of &mut" 'CL300[38]' "fn f(l: &mut Vec<Option<&mut Vec<i64>>>) { for x in l.iter() { match x { Some(y) => y.push(1), None => {} } } } fn main() { $v let mut l = vec![Some(&mut v)]; f(&mut l); }"
# Out of a variable: once.
for how in '{ t.0 }' 'if yes { t.0 } else { t.0 }' 'match yes { true => t.0, false => t.0 }' 'Some(t.0).unwrap()' '(t.0, 1).0' 'unsafe { t.0 }' 'id(t.0)'; do
  refused "twice $how" 'CL400[34]' "fn id(r: &mut Vec<i64>) -> &mut Vec<i64> { r } fn main() { let yes = true; $v let t: (&mut Vec<i64>, i64) = (&mut v, 1); let a = $how; let e: &i64 = &a[0]; let b = $how; wipe(b); println!(\"{}\", *e); }"
done
refused "twice by ?" 'CL400[34]' "fn f(o: Option<&mut Vec<i64>>) -> Option<i64> { let a = o?; let e: &i64 = &a[0]; let b = o?; wipe(b); println!(\"{}\", *e); Some(1) } fn main() { $v f(Some(&mut v)); }"
refused "an Option taken twice" CL4003 "fn main() { $v let o = Some(&mut v); let a = o.unwrap(); let b = o.unwrap(); a.push(1); b.push(2); }"
refused "a struct given away, then its field" CL4003 "fn eat(h: H) { h.r.push(1); } fn main() { $v let h = H { r: &mut v, n: 1 }; eat(h); h.r.push(2); }"
refused "a match on an enum that took it, then again" CL4003 "fn main() { $v let e = E::One(&mut v); let f = e; match e { E::One(r) => r.push(1), E::Nil => {} } match f { E::One(r) => r.push(1), E::Nil => {} } }"
# Twice out of an element, of a field that holds one, through two `&mut` to one place, out of a loop over a kept `into_iter()`.
two() {  # what, error, what comes before, how each of the two is made
  refused "twice $1" "$2" "fn main() { let yes = true; $v $3 let a = $4; let e: &i64 = &a[0]; let b = $4; wipe(b); println!(\"{}\", *e); }"
}
for how in 'list.get(0).unwrap()' 'list.first().unwrap()' 'list.last().unwrap()' '{ list[0] }'; do two "$how" 'CL[34]00[348]' 'let list = vec![&mut v];' "$how"; done
two 'm.get("k").unwrap()' 'CL[34]00[348]' 'let mut m: Map<String, &mut Vec<i64>> = Map::new(); m.insert("k", &mut v);' 'm.get("k").unwrap()'
for how in 't.0.unwrap()' '{ t.0 }.unwrap()' '(if yes { t.0 } else { None }).unwrap()'; do two "$how" 'CL400[34]' 'let t: (Option<&mut Vec<i64>>, i64) = (Some(&mut v), 1);' "$how"; done
refused "twice through two &mut to an Option" 'CL[34]00[348]' "fn main() { $v let mut o = Some(&mut v); let r1 = &mut o; let a = r1.unwrap(); let e: &i64 = &a[0]; let r2 = &mut o; let b = r2.unwrap(); wipe(b); println!(\"{}\", *e); }"
refused "twice by * of a &mut Option" 'CL[34]00[348]' "fn main() { $v let mut o = Some(&mut v); let r = &mut o; let p = *r; let q = *r; let a = p.unwrap(); let e: &i64 = &a[0]; wipe(q.unwrap()); println!(\"{}\", *e); }"
refused "a copy of an Option of a &mut" CL3008 "fn main() { $v let o = Some(&mut v); let p = o.clone(); let a = o.unwrap(); let e: &i64 = &a[0]; wipe(p.unwrap()); println!(\"{}\", *e); }"
refused "a kept into_iter(), then the list" CL4003 "fn main() { $v let list = vec![&mut v]; let it = list.into_iter(); for x in it { let e: &i64 = &x[0]; for y in list { wipe(y); } println!(\"{}\", *e); } }"
refused "into_iter() of * of what a match on a & shows" CL3008 "fn main() { $v let o = Some(vec![&mut v]); match &o { Some(q) => { let it = (*q).into_iter(); for x in it { x.push(1); } }, None => {} } }"
for how in 'for x in &list { wipe(x.unwrap()); }' 'for x in list.iter() { wipe(x.unwrap()); }' 'match &list[0] { Some(x) => wipe(x), None => {} }' 'let p = &list; let q = p[0]; wipe(q.unwrap());'; do
  refused "through a &: $how" CL3008 "fn main() { $v let list: Vec<Option<&mut Vec<i64>>> = vec![Some(&mut v)]; $how }"
done
# A loop over what a loop over a `&` shows changes nothing, also where the type is not written.
for how in 'q.iter_mut()' 'q.v.iter_mut()'; do
  refused "$how of what a loop over a & shows" CL3008 "struct P { v: Vec<i64> } fn main() { let l: $([ "$how" = 'q.iter_mut()' ] && echo 'Vec<Vec<i64>> = vec![vec![1]]' || echo 'Vec<P> = vec![P { v: vec![1] }]'); for q in &l { for x in $how { *x = 2; } } }"
done
# `*x = ..` where the type checker does not know x: the borrow checker does, and what is assigned is what x refers to.
for how in 'let o = Some(&a); let x = o.unwrap(); *x = 2;' 'let l = vec![&a]; for x in l { *x = 2; }' 'let r = &mut a; let l = vec![&r]; let x = l[0]; **x = 2;' 'let o = Some(a); let x = o.unwrap(); *x = 2;'; do
  refused "assigned through no &mut: $how" CL3008 "fn main() { let mut a: i64 = 1; $how println!(\"{}\", a); }"
done
refused "assigned while it is lent" CL4004 "fn main() { $v let o = Some(&mut v); let x = o.unwrap(); let e: &i64 = &x[0]; *x = vec![7]; println!(\"{}\", *e); }"
refused "a reference stored that does not last" CL4005 "fn main() { let a: i64 = 1; let mut k = &a; let o = Some(&mut k); let x = o.unwrap(); { let b: i64 = 9; *x = &b; } println!(\"{}\", *k); }"
for how in 300 -1 n 'n * 2' '"no"' 1.5 'if n > 5 { 300 } else { 4 }'; do
  refused "a u8 behind a reference gets $how" CL3003 "fn main() { let n: i64 = 6; let mut l: Vec<u8> = vec![1]; for x in &mut l { *x = $how; } println!(\"{}\", l[0]); }"
done
# What is not a second one goes on.
prints "each way, once" "2 3 4 5 6 7" "fn main() { let yes = true; $v
  { let o = Some(&mut v); let a = o.unwrap(); println!(\"{}\", a.len()); a.push(1); } { let t = (&mut v, 1); let a = { t.0 }; println!(\"{}\", a.len()); a.push(1); }
  { let h = H { r: &mut v, n: 1 }; let a = if yes { h.r } else { h.r }; println!(\"{}\", a.len()); a.push(1); } { let l = vec![&mut v]; for a in l { println!(\"{}\", a.len()); a.push(1); } }
  { let mut l = vec![&mut v]; let a = l.pop().unwrap(); println!(\"{}\", a.len()); a.push(1); } { let mut h = H { r: &mut v, n: 1 }; let m = &mut h; m.r.push(1); wipe(&mut *m.r); m.r.clear(); for i in 0..7 { m.r.push(i); } println!(\"{}\", h.r.len()); } }"
prints "lent, any number of times" "3 4 5 5" "fn main() { $v let mut h = H { r: &mut v, n: 1 }; for i in 0..3 { let m = &mut h; m.r.push(i); println!(\"{}\", m.r.len()); } let a = &h; let b = &h; println!(\"{}\", if a.n == b.n { b.r.len() } else { 0 }); }"
prints "another name for what a loop over a & or a match on a & shows" "1 2 1 2 1 2 1 2 1 2" "fn main() { $v let l = vec![H { r: &mut v, n: 1 }]; for q in &l { let a = q; show(a); let t = (q, 1); show(t.0); let w = vec![q, q]; show(w[1]); } let o = Some(l); match &o { Some(m) => { let k = { m }; show(&k[0]); for q in k { let c = if q.n > 0 { q } else { q }; show(c); } }, None => {} } }"
prints "through a &mut to a &mut: a cast, a result, a loop" "3 4 5 5" "fn same(q: &mut &mut Vec<i64>) -> &mut &mut Vec<i64> { return &mut *q; } fn main() { $v { let mut p = &mut v; let q = &mut p; let a = (*q) as &mut Vec<i64>; a.push(7); println!(\"{}\", a.len()); } { let mut p = &mut v; let a = same(&mut p); a.push(7); println!(\"{}\", a.len()); } { let mut l = vec![&mut v]; for q in &mut l { let a = { (*q) as &mut Vec<i64> }; a.push(7); println!(\"{}\", a.len()); } } println!(\"{}\", v.len()); }"
# A value without a name ends with its block. Nothing refers to it any longer, whether the `&` is written or not.
for how in 'r = &vec![4, 5];' 'r = &o.unwrap();' 'r = o.unwrap();' 'l.push(vec![4, 5]); r = l[0];' 'l.push(o.unwrap()); r = l[0];' 'l[0] = vec![4, 5]; r = l[0];' 'r = same(&vec![4, 5]);' 'r = same(o.unwrap());' 'r = make().list();' 'r = &make().v;' 'r = &vec![vec![4, 5]][0];'; do
  refused "kept beyond its block: $how" 'CL4005' "struct M { v: Vec<i64> } impl M { fn list(&self) -> &Vec<i64> { &self.v } } fn make() -> M { M { v: vec![4, 5] } } fn same(r: &Vec<i64>) -> &Vec<i64> { r } fn main() { let a: Vec<i64> = vec![3]; let mut r = &a; let o: Option<Vec<i64>> = Some(vec![4, 5]); let mut l: Vec<&Vec<i64>> = vec![&a]; { $how } println!(\"{}\", r[0]); }"
done
refused "a value where a &mut is" 'CL[34]00[35]' "fn main() { $v let mut o = Some(&mut v); match &mut o { Some(z) => { *z = vec![7, 8, 9]; }, None => {} } match &o { Some(z) => println!(\"{}\", z.len()), None => {} } }"
prints "a value without a name, in its block" "7 9 2 3 4 5" "struct M { v: Vec<i64> } impl M { fn list(&self) -> &Vec<i64> { &self.v } } fn make(n: i64) -> M { M { v: vec![n, 5] } } fn first(r: &Vec<i64>) -> &i64 { &r[0] } fn main() { println!(\"{}\", *first(&vec![7])); let k = *first(&vec![8]) + 1; println!(\"{}\", k); println!(\"{}\", make(2).list().len()); let mut i = 0; while *first(&vec![i]) < 3 { i += 1; } println!(\"{}\", i); let r = &vec![4, 5]; for x in r { println!(\"{}\", *x); } }"
prints "a method called on what another method returned" "9 3 3 2 3" "struct B { v: Vec<i64> } impl B { fn add(&mut self, n: i64) -> &mut B { self.v.push(n); self } fn me(&self) -> &B { self } fn sum(&self) -> i64 { let mut s = 0; for x in &self.v { s += *x; } s } }
  fn main() { let mut b = B { v: vec![] }; b.add(4).add(5); println!(\"{}\", b.sum()); let mut c = B { v: vec![] }; c.add(1).add(1).add(1); println!(\"{}\", c.v.len()); let q = { let o = Some(&c); o.unwrap().me() }; println!(\"{}\", q.v.len()); { let o = Some(&mut b); o.unwrap().v.pop(); } b.add(1).me(); println!(\"{}\", b.me().me().v.len()); println!(\"{}\", B { v: vec![] }.add(1).add(2).sum()); }"
refused "a chain of methods keeps what it came from lent" CL4004 "struct B { v: Vec<i64> } impl B { fn add(&mut self, n: i64) -> &mut B { self.v.push(n); self } } fn main() { let mut b = B { v: vec![] }; let r = b.add(1).add(2); b.v.clear(); println!(\"{}\", r.v.len()); }"
# Fields and elements of what the type checker does not know.
for how in 'let x = o.unwrap(); x.n = 4;' 'let x = l[0]; x.n = 4;' 'for x in &w { x.n = 4; }' 'let x = p.unwrap(); x.n = 4;'; do
  refused "a field changed through no &mut: $how" CL3008 "struct U { n: i64 } fn main() { let u = U { n: 1 }; let o = Some(&u); let l = vec![&u]; let w = vec![U { n: 2 }]; let p = Some(U { n: 3 }); $how println!(\"{}\", u.n); }"
done
refused "a field that is not there" CL3007 "struct U { n: i64 } fn main() { let mut u = U { n: 1 }; let o = Some(&mut u); let x = o.unwrap(); x.m = 4; }"
refused "a field gets another type" CL3003 "struct U { n: u8 } fn main() { let mut l = vec![U { n: 1 }]; for x in &mut l { x.n = 300; } }"
prints "a field and an element changed through a &mut whose type is not written" "z 3 5" "struct U { s: String, n: i64 } fn find(l: &mut Vec<U>, n: i64) -> Option<&mut U> { for u in l.iter_mut() { if u.n == n { return Some(u); } } None } fn main() { let mut l = vec![U { s: String::from(\"a\"), n: 1 }, U { s: String::from(\"b\"), n: 2 }]; match find(&mut l, 2) { Some(u) => { u.s = String::from(\"z\"); u.n += 1; }, None => {} } println!(\"{}\", l[1].s); println!(\"{}\", l[1].n); $v { let o = Some(&mut v); let x = o.unwrap(); x[0] = 4; x[0] += 1; } println!(\"{}\", v[0]); }"
prints "assigned through a &mut whose type is not written" "2 7 8 5 4 26 b! 9" "fn f(o: Option<&mut i64>) -> Option<i64> { let x = o?; *x += 4; Some(1) } fn main() { let mut a: i64 = 1; { let o = Some(&mut a); let x = o.unwrap(); *x = 2; } println!(\"{}\", a);
  { let mut r = &mut a; let o = Some(&mut r); let x = o.unwrap(); **x += 5; } println!(\"{}\", a); { let t = (&mut a, 1); for x in vec![t.0] { *x += t.1; } } println!(\"{}\", a); a = 1; f(Some(&mut a)); println!(\"{}\", a); $v { let o = Some(&mut v); let x = o.unwrap(); *x = vec![1, 2, 3, 4]; } println!(\"{}\", v.len());
  let mut l: Vec<u8> = vec![25]; for x in &mut l { *x = 1 + *x; } println!(\"{}\", l[0]); let mut s = vec![String::from(\"a\")]; for x in s.iter_mut() { *x = String::from(\"b\"); *x = format!(\"{}!\", x); } println!(\"{}\", s[0]); let k: i64 = 9; let mut m = vec![&a]; for x in &mut m { *x = &k; } println!(\"{}\", *m[0]); }"
prints "loops in loops: into_iter and iter_mut of a reference" "1 2 3 12 13 14 3 19" "struct P { n: i64 } fn main() { let mut l: Vec<Vec<i64>> = vec![vec![1, 2], vec![3]]; for q in &l { for x in q.into_iter() { println!(\"{}\", *x); } }
  for q in &mut l { for x in q.into_iter() { *x += 1; } q.push(0); } for q in l.iter_mut() { for x in q.iter_mut() { *x += 10; } } println!(\"{}\", l[0][0]); println!(\"{}\", l[0][1]); println!(\"{}\", l[1][0]); println!(\"{}\", l[0].len());
  let mut p: Vec<Vec<P>> = vec![vec![P { n: 4 }]]; for q in p.iter_mut() { for x in q.iter_mut() { x.n += 15; } } println!(\"{}\", p[0][0].n); }"
if command -v rustc >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then CC="$real" python3 "$root/tests/trust/gen_only_one.py" "$clack" || bad=1
else echo "ok   (not compared with rustc: it needs rustc and python3)"; fi
exit $bad
