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
# What is not a second one goes on.
prints "each way, once" "2 3 4 5 6 7" "fn main() { let yes = true; $v
  { let o = Some(&mut v); let a = o.unwrap(); println!(\"{}\", a.len()); a.push(1); } { let t = (&mut v, 1); let a = { t.0 }; println!(\"{}\", a.len()); a.push(1); }
  { let h = H { r: &mut v, n: 1 }; let a = if yes { h.r } else { h.r }; println!(\"{}\", a.len()); a.push(1); } { let l = vec![&mut v]; for a in l { println!(\"{}\", a.len()); a.push(1); } }
  { let mut l = vec![&mut v]; let a = l.pop().unwrap(); println!(\"{}\", a.len()); a.push(1); } { let mut h = H { r: &mut v, n: 1 }; let m = &mut h; m.r.push(1); wipe(&mut *m.r); m.r.clear(); for i in 0..7 { m.r.push(i); } println!(\"{}\", h.r.len()); } }"
prints "lent, any number of times" "3 4 5 5" "fn main() { $v let mut h = H { r: &mut v, n: 1 }; for i in 0..3 { let m = &mut h; m.r.push(i); println!(\"{}\", m.r.len()); } let a = &h; let b = &h; println!(\"{}\", if a.n == b.n { b.r.len() } else { 0 }); }"
prints "another name for what a loop over a & or a match on a & shows" "1 2 1 2 1 2 1 2 1 2" "fn main() { $v let l = vec![H { r: &mut v, n: 1 }]; for q in &l { let a = q; show(a); let t = (q, 1); show(t.0); let w = vec![q, q]; show(w[1]); } let o = Some(l); match &o { Some(m) => { let k = { m }; show(&k[0]); for q in k { let c = if q.n > 0 { q } else { q }; show(c); } }, None => {} } }"
prints "through a &mut to a &mut: a cast, a result, a loop" "3 4 5 5" "fn same(q: &mut &mut Vec<i64>) -> &mut &mut Vec<i64> { return &mut *q; } fn main() { $v { let mut p = &mut v; let q = &mut p; let a = (*q) as &mut Vec<i64>; a.push(7); println!(\"{}\", a.len()); } { let mut p = &mut v; let a = same(&mut p); a.push(7); println!(\"{}\", a.len()); } { let mut l = vec![&mut v]; for q in &mut l { let a = { (*q) as &mut Vec<i64> }; a.push(7); println!(\"{}\", a.len()); } } println!(\"{}\", v.len()); }"
if command -v rustc >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then CC="$real" python3 "$root/tests/trust/gen_only_one.py" "$clack" || bad=1
else echo "ok   (not compared with rustc: it needs rustc and python3)"; fi
exit $bad
