#!/usr/bin/env bash
# What the type checker leaves open (`_`) the borrow checker knows, or refuses: a `&` never becomes a `&mut`, a copy is known to be one,
# and what a function stores is known when one argument holds it all. The programs refused here with CL3008, CL4003, CL4004 or CL4005
# read freed memory, or changed what was only lent for reading, when they were accepted. The others print what rustc makes of them, and
# are clean under AddressSanitizer.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-whole.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
if "${CC:-cc}" -fsanitize=address "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  printf '#!/bin/sh\nexec %s -fsanitize=address -fno-omit-frame-pointer "$@"\n' "${CC:-cc}" > "$tmp/cc"; chmod +x "$tmp/cc"; export CC="$tmp/cc"
  case $(uname) in Darwin) export ASAN_OPTIONS=detect_stack_use_after_return=1;; *) export ASAN_OPTIONS=detect_stack_use_after_return=1:detect_leaks=0;; esac
fi
refused() {  # what, error, program
  printf '%s\n' "$3" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q "$2" "$tmp/log"; then echo "ok   $1"; else echo "FAIL $1: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # what, output, program
  printf '%s\n' "$3" > "$tmp/p.cl"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$2 " ]; then echo "ok   $1"; else echo "FAIL $1: expected [$2], got [${got:0:300}]"; bad=1; fi
}

# 1. A `&` that the type checker sees as `_` never becomes a `&mut`: not as a variable, an argument, a receiver, a part, or a result.
refused "a & out of an Option given to a let with a &mut type" CL3008 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let v: Vec<i64> = vec![10, 20]; let elem: &i64 = &v[0]; let o = Some(&v); let r: &mut Vec<i64> = o.unwrap(); r.clear(); for i in 0..100 { r.push(i); } println!("{}", *elem); }'
refused "the same returned" CL3008 'fn evil(v: &Vec<i64>) -> &mut Vec<i64> { Some(v).unwrap() } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; evil(&v).clear(); println!("{}", *e); }'
refused "a & in a tuple as an argument" CL3008 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let t = (&v, 1); wipe(t.0); println!("{}", *e); }'
refused "as the receiver of a &mut self method" CL3008 'struct W { v: Vec<i64> } impl W { fn wipe(&mut self) { self.v.clear(); } } fn main() { let w = W { v: vec![1] }; let e = &w.v[0]; let t = (&w, 1); t.0.wipe(); println!("{}", *e); }'
refused "a & out of a map" CL3008 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut m: Map<String, &Vec<i64>> = Map::new(); m.insert("a", &v); wipe(m.get("a").unwrap()); println!("{}", *e); }'
refused "in a field" CL3008 'struct H { r: &mut Vec<i64> } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let o = Some(&v); let h = H { r: o.unwrap() }; h.r.clear(); println!("{}", *e); }'
refused "in a variant" CL3008 'enum E { A(&mut Vec<i64>), B } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let t = (&v, 1); let x = E::A(t.0); match x { E::A(r) => { r.clear(); }, E::B => {} } println!("{}", *e); }'
refused "assigned to a &mut variable" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut r = &mut w; let o = Some(&v); r = o.unwrap(); r.clear(); println!("{}", *e); }'
refused "out of an Option assigned later" CL3008 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut o = None; o = Some(&v); match o { Some(r) => { wipe(r); }, None => {} } println!("{}", *e); }'
refused "inside a Result argument" CL3008 'fn f(r: Result<&mut Vec<i64>, String>) { r.unwrap().clear(); } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let o: Result<&Vec<i64>, String> = Ok(&v); f(o); println!("{}", *e); }'
refused "pushed to a vector of &mut" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut q: Vec<&mut Vec<i64>> = vec![&mut w]; let o = Some(&v); q.push(o.unwrap()); q[1].clear(); println!("{}", *e); }'
refused "an element behind it" CL3008 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20]]; let e = &v[0][0]; let t = (&v, 1); t.0[0].clear(); println!("{}", *e); }'
refused "&mut of a field behind it" CL3008 'struct S { n: i64 } fn main() { let s = S { n: 1 }; let t = (&s, 1); let r = &mut t.0.n; *r = 5; println!("{}", s.n); }'
refused "inside an Option argument" CL3008 'fn f(o: Option<&mut Vec<i64>>) { o.unwrap().clear(); } fn main() { let v: Vec<i64> = vec![1]; let e = &v[0]; let o = Some(&v); f(o); println!("{} {}", v.len(), *e); }'
refused "in an array beside a &mut" CL3008 'fn main() { let v: Vec<i64> = vec![1]; let mut w: Vec<i64> = vec![2]; let a = Some(&mut w); let b = Some(&v); let arr = [a.unwrap(), b.unwrap()]; arr[1].clear(); println!("{}", v.len()); }'
refused "from one branch of an if" CL3008 'fn main() { let v: Vec<i64> = vec![1]; let mut w: Vec<i64> = vec![2]; let a = Some(&mut w); let b = Some(&v); let r = if v.len() == 5 { a.unwrap() } else { b.unwrap() }; r.clear(); println!("{}", v.len()); }'
refused "from one arm of a match" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let a = Some(&mut w); let b = Some(&v); let r = match 1 { 0 => a.unwrap(), _ => b.unwrap() }; r.clear(); println!("{}", *e); }'
refused "a receiver where a type of ours has the method, too" CL3008 'struct Q { n: i64 } impl Q { fn clear(&mut self) { self.n = 0; } } fn main() { let v: Vec<i64> = vec![1]; let o = Some(&v); o.unwrap().clear(); let mut q = Q { n: 1 }; q.clear(); println!("{}", v.len()); }'
refused "without a variable" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; Some(&v).unwrap().clear(); println!("{}", *e); }'
refused "out of what a function returned" CL3008 'fn f(v: &Vec<i64>) -> Option<&Vec<i64>> { Some(v) } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; f(&v).unwrap().clear(); println!("{}", *e); }'
refused "assigned to a field of a tuple" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut t: (&mut Vec<i64>, i64) = (&mut w, 1); let o = Some(&v); t.0 = o.unwrap(); t.0.clear(); println!("{}", *e); }'
refused "out of unwrap_or" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let o = Some(&v); let r = o.unwrap_or(&mut w); r.clear(); println!("{}", *e); }'
refused "stored through a &mut &mut" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut r = &mut w; let o = Some(&v); { let mr = &mut r; *mr = o.unwrap(); } r.clear(); println!("{}", *e); }'
refused "out of a vector filled later" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut q = vec![]; q.push(&v); q[0].clear(); println!("{}", *e); }'
refused "to a method that two types have" CL3008 'struct A { n: i64 } struct B { n: i64 } impl A { fn eat(&self, v: &mut Vec<i64>) { v.clear(); } } impl B { fn eat(&self, v: &mut Vec<i64>) { v.push(1); } } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let a = Some(A { n: 1 }); let o = Some(&v); a.unwrap().eat(o.unwrap()); println!("{}", *e); }'
refused "by return" CL3008 'fn f(c: bool, a: &Vec<i64>, b: &mut Vec<i64>) -> &mut Vec<i64> { let o = Some(a); if c { return o.unwrap(); } b } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w = vec![1]; f(true, &v, &mut w).clear(); println!("{}", *e); }'
refused "in a tuple argument" CL3008 'fn f(p: (&mut Vec<i64>, i64)) { p.0.clear(); } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let t = (&v, 1); f(t); println!("{}", *e); }'
refused "in a vector argument" CL3008 'fn f(p: Vec<&mut Vec<i64>>) { p[0].clear(); } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let q = vec![&v]; f(q); println!("{}", *e); }'
refused "in a vector lent with &mut" CL3008 'fn f(p: &mut Vec<&mut Vec<i64>>) { p[0].clear(); } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut q = vec![&v]; f(&mut q); println!("{}", *e); }'
refused "a & put where a &mut was" CL3008 'fn f(p: &mut Option<&Vec<i64>>, v: &Vec<i64>) { *p = Some(v); } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut o = Some(&mut w); f(&mut o, &v); o.unwrap().clear(); println!("{}", *e); }'
refused "assigned to a field" CL3008 'struct H { r: &mut Vec<i64> } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut w: Vec<i64> = vec![1]; let mut h = H { r: &mut w }; let t = (&v, 1); h.r = t.0; h.r.clear(); println!("{}", *e); }'
refused "a field of it as receiver" CL3008 'struct S { v: Vec<i64> } fn main() { let s = S { v: vec![1, 2] }; let e = &s.v[0]; let o = Some(&s); let p = o.unwrap(); p.v.clear(); println!("{}", *e); }'
refused "&mut of a field of an element" CL3008 'struct S { v: Vec<i64> } fn main() { let s = S { v: vec![1, 2] }; let e = &s.v[0]; let q = vec![&s]; let m = &mut q[0].v; m.clear(); println!("{}", *e); }'
refused "iter_mut() of it" CL3008 'fn main() { let v: Vec<Vec<i64>> = vec![vec![1, 2]]; let e = &v[0][0]; let o = Some(&v); for x in o.unwrap().iter_mut() { x.clear(); } println!("{}", *e); }'
refused "inserted into a map" CL3008 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut m: Map<String, &mut Vec<i64>> = Map::new(); let o = Some(&v); m.insert("a", o.unwrap()); m.get("a").unwrap().clear(); println!("{}", *e); }'
refused "out of ?" CL3008 'fn f(r: Result<&Vec<i64>, String>) -> Result<i64, String> { let v = r?; v.clear(); Ok(1) } fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; f(Ok(&v)); println!("{}", *e); }'
refused "behind two of them" CL3008 'fn main() { let v: Vec<Vec<i64>> = vec![vec![1, 2]]; let e = &v[0][0]; let r = &v; let g = &r; let t = (g, 1); t.0[0].clear(); println!("{}", *e); }'
refused "a type that is known only further down" CL3003 'fn main() { let v: Vec<i64> = vec![10, 20]; let e = &v[0]; let mut o = None; let mut i = 0; while i < 2 { if i == 1 { o.unwrap().clear(); } o = Some(&v); i += 1; } println!("{}", *e); }'
prints "a match over a & in a tuple" "2" 'fn main() { let o: Option<Vec<i64>> = Some(vec![1, 2]); let t = (&o, 1); match t.0 { Some(v) => { println!("{}", v.len()); }, None => {} } }'
prints "a loop over a & in a tuple" "1 2" 'fn main() { let v: Vec<Vec<i64>> = vec![vec![1], vec![2, 3]]; let t = (&v, 1); for s in t.0 { println!("{}", s.len()); } }'
prints "a &mut out of an Option as an argument" "100" 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let mut v: Vec<i64> = vec![10, 20]; let o = Some(&mut v); wipe(o.unwrap()); println!("{}", v.len()); }'
prints "a &mut in a tuple, used twice" "101" 'fn wipe(r: &mut Vec<i64>) { r.clear(); for i in 0..100 { r.push(i); } } fn main() { let mut v: Vec<i64> = vec![10, 20]; { let t = (&mut v, 1); wipe(t.0); t.0.push(7); } println!("{}", v.len()); }'
prints "a loop over a &mut in a tuple" "2 2" 'fn main() { let mut a: Vec<Vec<i64>> = vec![vec![1], vec![2]]; { let t = (&mut a, 1); for x in t.0 { x.push(5); } } println!("{} {}", a[0].len(), a[1].len()); }'
prints "iter_mut() of a vector of &mut" "3 2" 'fn main() { let mut a: Vec<i64> = vec![1]; let mut b: Vec<i64> = vec![2]; let mut q = vec![&mut a, &mut b]; for x in q.iter_mut() { x.push(5); } q[0].push(6); println!("{} {}", a.len(), b.len()); }'
prints "a &mut out of a match and an if with a panic" "3" 'fn main() { let mut a: Vec<i64> = vec![1]; let r = match Some(&mut a) { Some(x) => x, None => panic!("n") }; r.push(3); let s = if r.len() > 1 { r } else { panic!("m") }; s.push(4); println!("{}", a.len()); }'
prints "a &mut out of a match on a part of a tuple" "1" 'fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (Some(&mut v), 1); let mut o = t.0; let b = match o { Some(x) => x, None => panic!("n") }; b.clear(); println!("{}", 1); }'
# 2. One argument that holds both the place and the reference stored there.
refused "a tuple with both" CL4005 'fn store_tup(t: (&mut Vec<&i64>, &i64)) { t.0.push(t.1); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; store_tup((dst, &b)); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a struct with both" CL4005 'struct Pair { dst: &mut Vec<&i64>, src: &i64 } fn store(p: Pair) { p.dst.push(p.src); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; store(Pair { dst: dst, src: &b }); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a struct with both, a field assigned" CL4005 'struct H { r: &i64 } struct Pair { dst: &mut H, src: &i64 } fn store(p: Pair) { p.dst.r = p.src; } fn mk(dst: &mut H) { let b: i64 = 123456; store(Pair { dst: dst, src: &b }); } fn main() { let a: i64 = 1; let mut h = H { r: &a }; mk(&mut h); println!("{}", *h.r); }'
refused "a variant with both" CL4005 'struct H { r: &i64 } enum Both { Pair { dst: &mut H, src: &i64 }, No } fn store(p: Both) { match p { Both::Pair { dst, src } => { dst.r = src; }, Both::No => {} } } fn mk(dst: &mut H) { let b: i64 = 123456; store(Both::Pair { dst: dst, src: &b }); } fn main() { let a: i64 = 1; let mut h = H { r: &a }; mk(&mut h); println!("{}", *h.r); }'
refused "a tuple with both, lent" CL4005 'fn store(t: &mut (&mut Vec<&i64>, &i64)) { t.0.push(t.1); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; let mut t = (dst, &b); store(&mut t); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "through another function" CL4005 'fn store(t: (&mut Vec<&i64>, &i64)) { t.0.push(t.1); } fn outer(t: (&mut Vec<&i64>, &i64)) { store(t); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; outer((dst, &b)); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a method that takes it" CL4005 'struct Pair { dst: &mut Vec<&i64>, src: &i64 } impl Pair { fn go(self) { self.dst.push(self.src); } } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; let p = Pair { dst: dst, src: &b }; p.go(); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a method that borrows it" CL4005 'struct Pair { dst: &mut Vec<&i64>, src: &i64 } impl Pair { fn go(&mut self) { self.dst.push(self.src); } } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; let mut p = Pair { dst: dst, src: &b }; p.go(); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "inside an Option" CL4005 'fn store(o: Option<(&mut Vec<&i64>, &i64)>) { match o { Some(t) => { t.0.push(t.1); }, None => {} } } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; store(Some((dst, &b))); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a vector of references with it" CL4005 'fn store(t: (&mut Vec<&i64>, Vec<&i64>)) { t.0.push(t.1[0]); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; store((dst, vec![&b])); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "a function that calls itself" CL4005 'fn store(t: (&mut Vec<&i64>, &i64), n: i64) { if n > 0 { store(t, n - 1); } else { t.0.push(t.1); } } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; store((dst, &b), 3); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
refused "an element of another vector lent with it" CL4005 'fn store(t: (&mut Vec<&i64>, &mut Vec<&i64>)) { t.0.push(t.1[0]); } fn mk(dst: &mut Vec<&i64>) { let b: i64 = 123456; let mut w: Vec<&i64> = vec![&b]; store((dst, &mut w)); } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; mk(&mut dst); println!("{}", *dst[1]); }'
prints "the same with what lives long enough" "3 2" 'fn store(t: (&mut Vec<&i64>, &i64)) { t.0.push(t.1); } fn main() { let a: i64 = 1; let b: i64 = 2; let mut dst: Vec<&i64> = vec![&a]; store((&mut dst, &b)); store((&mut dst, &a)); println!("{} {}", dst.len(), *dst[1]); }'
prints "only a number goes there" "2 5" 'struct Ctx { out: &mut Vec<i64>, src: &i64 } fn add(c: Ctx) { c.out.push(*c.src); } fn mk(out: &mut Vec<i64>) { let b: i64 = 5; add(Ctx { out: out, src: &b }); } fn main() { let mut v: Vec<i64> = vec![]; mk(&mut v); mk(&mut v); println!("{} {}", v.len(), v[1]); }'
prints "only a String goes there" "2 hello" 'struct Log { out: &mut Vec<String>, name: &String } impl Log { fn say(&mut self, s: String) { self.out.push(s); } } fn mk(out: &mut Vec<String>) { let n = String::from("n"); let mut l = Log { out: out, name: &n }; l.say(String::from("hello")); l.say(String::from("x")); } fn main() { let mut v: Vec<String> = vec![]; mk(&mut v); println!("{} {}", v.len(), v[0]); }'
prints "only read" "6 1" 'fn store(t: (&mut Vec<&i64>, &i64)) -> i64 { let n = *t.1; t.0.len() as i64 + n } fn mk(dst: &mut Vec<&i64>) -> i64 { let b: i64 = 5; store((dst, &b)) } fn main() { let a: i64 = 1; let mut dst: Vec<&i64> = vec![&a]; println!("{} {}", mk(&mut dst), dst.len()); }'
prints "matched out of an Option" "1 4" 'fn store(o: Option<(&mut Vec<i64>, i64)>) { match o { Some(t) => { t.0.push(t.1); }, None => {} } } fn main() { let mut dst: Vec<i64> = vec![]; store(Some((&mut dst, 4))); println!("{} {}", dst.len(), dst[0]); }'
prints "matched out of an Option, with a reference" "1 4" 'fn store(o: Option<(&mut Vec<&i64>, &i64)>) { match o { Some(t) => { t.0.push(t.1); }, None => {} } } fn main() { let a: i64 = 4; let mut dst: Vec<&i64> = vec![]; store(Some((&mut dst, &a))); println!("{} {}", dst.len(), dst[0]); }'
# 3. A loop or a match over a `&` whose type is not written binds copies.
refused "a loop over a variable with iter()" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let mut r: &i64 = &v[0][0]; let it = v.iter(); for x in it { r = &x[0]; } println!("{}", *r); }'
refused "over that of an array" CL4005 'fn main() { let v: [Vec<i64>; 1] = [vec![10, 20]]; let mut r: &i64 = &v[0][0]; let it = v.iter(); for x in it { r = &x[0]; } println!("{}", *r); }'
refused "over iter().into_iter()" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let mut r: &i64 = &v[0][0]; for x in v.iter().into_iter() { r = &x[0]; } println!("{}", *r); }'
refused "over iter() in a tuple" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let mut r: &i64 = &v[0][0]; let t = (v.iter(), 1); for x in t.0 { r = &x[0]; } println!("{}", *r); }'
refused "over iter() in an Option" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let mut r: &i64 = &v[0][0]; let o = Some(v.iter()); for x in o.unwrap() { r = &x[0]; } println!("{}", *r); }'
refused "over iter() from an if" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let mut r: &i64 = &v[0][0]; let it = if v.len() > 1 { v.iter() } else { v.iter() }; for x in it { r = &x[0]; } println!("{}", *r); }'
refused "over a & in a tuple" CL4005 'fn main() { let v: Vec<Vec<i64>> = vec![vec![1], vec![2, 3]]; let t = (&v, 1); let mut r = &v[0][0]; for s in t.0 { r = &s[0]; } println!("{}", *r); }'
refused "a match on a & in a tuple" CL4005 'fn main() { let o: Option<Vec<i64>> = Some(vec![10]); let z = 1; let mut r: &i64 = &z; let t = (&o, 1); match t.0 { Some(x) => { r = &x[0]; }, None => {} } println!("{}", *r); }'
refused "over iter() of a field behind a &" CL4005 'struct S { v: Vec<Vec<i64>> } fn main() { let s = S { v: vec![vec![10]] }; let mut r: &i64 = &s.v[0][0]; let p = &s; let it = p.v.iter(); for x in it { r = &x[0]; } println!("{}", *r); }'
refused "returned out of the loop" CL4005 'fn first(v: &Vec<Vec<i64>>) -> &i64 { let it = v.iter(); for x in it { return &x[0]; } panic!("none") } fn main() { let v = vec![vec![10, 20]]; println!("{}", *first(&v)); }'
refused "iter_mut() of a &, by a variable" CL3008 'fn main() { let v: Vec<i64> = vec![1]; let r = &v; let it = r.iter_mut(); for x in it { *x += 1; } println!("{}", v[0]); }'
prints "what the elements hold, read" "40 2" 'fn main() { let v: Vec<Vec<i64>> = vec![vec![10, 20], vec![30]]; let it = v.iter(); let mut n = 0; for x in it { n += x[0]; } println!("{} {}", n, v.len()); }'
prints "elements that are numbers" "30" 'fn main() { let v: Vec<i64> = vec![10, 20]; let it = v.iter(); let mut n = 0; for x in it { n += *x; } println!("{}", n); }'
prints "elements that are references" "6" 'fn main() { let a = 5; let b = 6; let v = vec![&a, &b]; let it = v.iter(); let mut r = &a; for x in it { r = *x; } println!("{}", *r); }'
prints "a variable with iter_mut() changes the vector" "2 2" 'fn main() { let mut v: Vec<Vec<i64>> = vec![vec![1], vec![2]]; { let it = v.iter_mut(); for x in it { x.push(9); } } println!("{} {}", v[0].len(), v[1].len()); }'
prints "the same behind a &mut" "3 3" 'fn grow(v: &mut Vec<Vec<i64>>) { let it = v.iter_mut(); for x in it { x.push(9); } for x in v.iter_mut() { x.push(3); } } fn main() { let mut v: Vec<Vec<i64>> = vec![vec![1], vec![2]]; grow(&mut v); println!("{} {}", v[0].len(), v[1].len()); }'
# 4. What was stored through a `&mut` in something whose type is not written: one `&mut` is still handed out once.
refused "an Option out of a tuple, unwrapped twice" CL4003 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; put(&mut o, &mut v); let a = o.unwrap(); let elem = &a[0]; let b = o.unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "repeated in an array" CL4004 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; put(&mut o, &mut v); let arr = [o; 2]; let a = arr[0].unwrap(); let elem = &a[0]; let b = arr[1].unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "repeated in a vector" CL4004 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; put(&mut o, &mut v); let arr = vec![o; 2]; let a = arr[0].unwrap(); let elem = &a[0]; let b = arr[1].unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "an Option with its type, unwrapped twice" CL4003 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let mut o: Option<&mut Vec<i64>> = None; put(&mut o, &mut v); let a = o.unwrap(); let elem = &a[0]; let b = o.unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "in a field" CL4003 'struct W { o: Option<&mut Vec<i64>> } fn put(w: &mut W, v: &mut Vec<i64>) { w.o = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let mut w = W { o: None }; put(&mut w, &mut v); let a = w.o.unwrap(); let elem = &a[0]; let b = w.o.unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "in a vector out of a tuple, and the owner changed" CL4004 'fn put(dst: &mut Vec<&mut Vec<i64>>, v: &mut Vec<i64>) { dst.push(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Vec<&mut Vec<i64>>, i64) = (vec![], 1); let mut o = t.0; put(&mut o, &mut v); let a = o.pop().unwrap(); let elem = &a[0]; v.clear(); for i in 0..100 { v.push(i); } println!("{}", *elem); }'
refused "stored through a variable, then given to two" CL4003 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; let r = &mut o; put(r, &mut v); let p = o; let a = o.unwrap(); let elem = &a[0]; let b = p.unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "in a tuple" CL4003 'fn put(dst: &mut (Option<&mut Vec<i64>>, i64), v: &mut Vec<i64>) { dst.0 = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let mut o: (Option<&mut Vec<i64>>, i64) = (None, 1); put(&mut o, &mut v); let a = o.0.unwrap(); let elem = &a[0]; let b = o.0.unwrap(); b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "matched twice" CL4003 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; put(&mut o, &mut v); let a = match o { Some(x) => x, None => panic!("n") }; let elem = &a[0]; let b = match o { Some(x) => x, None => panic!("n") }; b.clear(); for i in 0..100 { b.push(i); } println!("{}", *elem); }'
refused "a reference two references deep" CL4005 'fn main() { let z: i64 = 7; let mut q: &i64 = &z; let mut v: Vec<&i64> = vec![&z]; { let mut o = Some(&mut v); let b: i64 = 5; match &mut o { Some(x) => { x.push(&b); }, None => {} } q = o.unwrap()[1]; } println!("{}", *q); }'
refused "the same through &mut &mut" CL4005 'fn main() { let z = 7; let mut v: Vec<&i64> = vec![&z]; let mut q: &i64 = &z; let mut m = &mut v; let r = &mut m; { let b = 5; (**r).push(&b); q = (**r)[1]; } println!("{}", *q); }'
refused "a &mut out of a match, given to two names" CL4003 'fn main() { let mut v: Vec<i64> = vec![1, 2]; let mut a: &mut Vec<i64> = match Some(&mut v) { Some(q) => q, None => panic!("n") }; let mut b = a; let e = &b[0]; a.clear(); for i in 0..100 { a.push(i); } println!("{}", *e); }'
refused "a &mut out of an Option, lent again with &mut *" CL4004 'fn main() { let mut v: Vec<i64> = vec![1, 2]; let mut r2 = Some(&mut v).unwrap(); let mut r3 = &mut *r2; let e = &r3[0]; r2.clear(); for i in 0..100 { r2.push(i); } println!("{}", *e); }'
prints "the same from a tuple, one after the other" "4 4" 'fn main() { let mut v: Vec<i64> = vec![1, 2]; let t = (&mut v, 1); { let r3 = &mut *t.0; r3.push(1); } t.0.push(4); let q = &*t.0; println!("{} {}", q.len(), t.0.len()); }'
prints "unwrapped once" "3" 'fn put(dst: &mut Option<&mut Vec<i64>>, v: &mut Vec<i64>) { *dst = Some(v); } fn main() { let mut v: Vec<i64> = vec![10, 20]; let t: (Option<&mut Vec<i64>>, i64) = (None, 1); let mut o = t.0; put(&mut o, &mut v); let a = o.unwrap(); a.push(3); println!("{}", v.len()); }'
# 5. A `&mut` to a `&`, in a variable.
refused "a loop over it" CL3008 'fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; let mr = &mut r; for x in mr { *x += 10; } println!("{} {} {}", v[0], v[1], v[2]); }'
refused "a match on it" CL3008 'fn main() { let o: Option<Vec<i64>> = Some(vec![1]); let mut r: &Option<Vec<i64>> = &o; let mr = &mut r; match mr { Some(v) => { v.push(30); }, None => {} } println!("{}", o.unwrap().len()); }'
refused "a loop over it as a parameter" CL3008 'fn f(mr: &mut &Vec<i64>) { for x in mr { *x += 10; } } fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; f(&mut r); println!("{}", v[0]); }'
refused "a loop where the & came out of an Option" CL3008 'fn main() { let v: Vec<i64> = vec![1, 2, 3]; let o = Some(&v); let mut r = o.unwrap(); let mr = &mut r; for x in mr { *x += 10; } println!("{}", v[0]); }'
refused "a match where the & came out of a tuple" CL3008 'fn main() { let o: Option<Vec<i64>> = Some(vec![1]); let t = (&o, 1); let mut r = t.0; let mr = &mut r; match mr { Some(v) => { v.push(30); }, None => {} } println!("{}", o.unwrap().len()); }'
refused "a loop over &mut of a field" CL3008 'struct H { r: &Vec<i64> } fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut h = H { r: &v }; for x in &mut h.r { *x += 10; } println!("{}", v[0]); }'
refused "a method on it" CL3008 'fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; let mr = &mut r; let q = mr; q.push(4); println!("{}", v.len()); }'
refused "an element assigned" CL3008 'fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; let mr = &mut r; mr[0] = 9; println!("{}", v[0]); }'
refused "&mut of an element" CL3008 'fn main() { let v: Vec<i64> = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; let mr = &mut r; let e = &mut mr[0]; *e = 9; println!("{}", v[0]); }'
refused "a part of the match by another name" CL3008 'fn main() { let o: Option<Vec<i64>> = Some(vec![1]); let t = (&o, 1); let mut r = t.0; let mr = &mut r; match mr { Some(v) => { let w = v; w.push(30); }, None => {} } println!("{}", o.unwrap().len()); }'
refused "a field assigned" CL3008 'struct S { x: i64 } fn main() { let s = S { x: 1 }; let mut r: &S = &s; let mr = &mut r; mr.x = 5; println!("{}", s.x); }'
prints "the & itself replaced" "3 5" 'fn main() { let v: Vec<i64> = vec![1, 2]; let w: Vec<i64> = vec![5, 6, 7]; let mut r: &Vec<i64> = &v; { let mr = &mut r; *mr = &w; } println!("{} {}", r.len(), r[0]); }'
prints "a &mut to the thing itself" "12 2" 'fn main() { let mut v: Vec<i64> = vec![1, 2]; { let mr = &mut v; for x in mr { *x += 10; } } let mut o = Some(vec![1]); { let mo = &mut o; match mo { Some(x) => { x.push(3); }, None => {} } } println!("{} {}", v[1], o.unwrap().len()); }'
prints "a match that only reads" "1" 'fn main() { let o: Option<Vec<i64>> = Some(vec![1]); let mut r: &Option<Vec<i64>> = &o; let mr = &mut r; match mr { Some(v) => { println!("{}", v.len()); }, None => {} } }'
# 6. The number of arguments of a method.
refused "String.len with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.len(1); }'
refused "String.is_empty with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.is_empty(1); }'
refused "String.trim with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.trim(1); }'
refused "String.to_lower with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.to_lower(1); }'
refused "String.to_upper with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.to_upper(1); }'
refused "String.lines with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.lines(1); }'
refused "String.to_string with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.to_string(1); }'
refused "String.clone with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.clone(1); }'
refused "String.as_str with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.as_str(1); }'
refused "String.parse_i64 with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.parse_i64(1); }'
refused "String.bytes with one" CL3006 'fn main() { let s = String::from("  hi  "); let x = s.bytes(1); }'
refused "String.len of an element" CL3006 'fn main() { let v = vec![String::from("hi")]; let x = v[0].len(1); println!("{}", x); }'
refused "str.len with two" CL3006 'fn f(s: &str) -> usize { s.len(3, 4) } fn main() { println!("{}", f("abc")); }'
refused "Vec.len with one" CL3006 'struct T { n: i64 } impl T { fn len(&self) -> i64 { self.n } } fn main() { let t = T { n: 2 }; let v: Vec<i64> = vec![1]; let m: Map<String, i64> = Map::new(); println!("{} {} {}", t.len(), v.len(5), m.len()); }'
refused "is_empty and is_some with one" CL3006 'fn main() { let v: Vec<i64> = vec![1]; let o = Some(1); println!("{} {}", v.is_empty(3), o.is_some(4)); }'
refused "a method of ours with one too many" CL3006 'struct T { n: i64 } impl T { fn val(&self) -> i64 { self.n } } fn main() { let t = T { n: 2 }; println!("{}", t.val(5)); }'
prints "methods of ours with the same names" "3 6 3" 'struct T { n: i64 } impl T { fn len(&self, k: i64) -> i64 { self.n + k } fn trim(&self, k: i64) -> i64 { self.n * k } } fn main() { let t = T { n: 2 }; let s = String::from("abc"); println!("{} {} {}", t.len(1), t.trim(3), s.len()); }'
prints "none, as declared" "6 hi false 2" 'fn main() { let s = String::from("  hi  "); println!("{} {} {} {}", s.len(), s.trim(), s.is_empty(), s.to_upper().trim().len()); }'
if [ $bad = 0 ]; then echo "whole types: all good"; fi
exit $bad
