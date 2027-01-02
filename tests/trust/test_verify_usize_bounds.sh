#!/usr/bin/env bash
# What the verifier says of usize, isize, u64, `&`, `>>`, shift counts and the length of a list. good.cl: what is proved, so that no check is
# left in the program. bad.cl: every function does something wrong when it is called so, none of that may be called proved, and built both
# ways the program ends with a panic. Last, 32 bits of usize on WebAssembly.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-usize-bounds.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
fail() { echo "FAIL $*"; exit 1; }
# One line for each obligation: function kind status
said() {
  "$clack" verify "${@:2}" --emit-evidence "$tmp/evidence.json" "$1" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "verify $1"; }
  tr '{' '\n' < "$tmp/evidence.json" | sed -n 's/^"function":"\([^"]*\)","kind":"\([^"]*\)",.*"status":"\([^"]*\)","reason".*/\1 \2 \3/p'
}
# count FUNCTION KIND STATUS
count() { grep -c "^$1 $2 $3\$" "$tmp/said" || true; }

cat > "$tmp/good.cl" <<'E'
fn while_loop(v: &[i64]) -> i64 { let mut t = 0i64; let mut i = 0usize; while i < v.len() { t ^= v[i]; i += 1; } t }
fn for_loop(v: &Vec<i64>) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= v[i]; } t }
fn own_list(v: Vec<i64>) -> i64 { let n = v.len(); let mut t = 0i64; for i in 0..n { t ^= v[i]; } t }
fn more_than(v: &[i64]) -> i64 { if v.len() > 2 { v[0] ^ v[1] ^ v[2] } else { 0 } }
fn but_one(v: &[i64]) -> i64 { let mut t = 0i64; let mut i = 0usize; while i < v.len() - 1 { t ^= v[i] ^ v[i + 1]; i += 1; } t }
fn last_one(v: &[i64]) -> i64 { if v.is_empty() { return 0; } v[v.len() - 1] }
fn both(v: &[i64], i: usize, j: usize) -> i64 { if i < v.len() && j < v.len() { v[i] ^ v[j] } else { 0 } }
fn bits_of(t: [i64; 1024], x: u64) -> i64 { t[((x >> 24) & 1023) as usize] }
fn top_bits(t: [i64; 16], x: u64) -> i64 { t[(x >> 60) as usize] }
fn shifts(x: u64, y: i64, k: u32) -> u64 { let s = k & 31; (x >> 7) ^ (x << s) ^ ((y >> s) as u64) ^ ((y << 3) as u64) }
fn rest(v: &[i64], h: usize) -> i64 { if v.len() > 0 { v[h % v.len()] } else { 0 } }
fn stores(v: &mut Vec<i64>) { for i in 0..v.len() { let x = v[i]; v[i] = x ^ 1; let y = v[i]; v[i] = y ^ 2; } }
fn after_push(v: &mut Vec<i64>) -> i64 { v.push(4); v.pop(); if v.len() > 1 { v[1] } else { 0 } }
fn sum_up() -> usize { let mut s = 0usize; let mut i = 0usize; while i < 1000 { s += i; i += 1; } s }
fn to_n(n: u64) -> u64 { let mut i = 0u64; while i < n { i += 1; } i }
fn signed(n: isize) -> isize { let mut i: isize = 0; while i < n { i += 1; } i }
fn asked(v: &[i64], i: usize) -> i64 requires { i < v.len() } { v[i] }
fn asks(v: &[i64]) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= asked(v, i); } t }
fn main() {
    let v = vec![3i64, 5, 9]; let mut w = v.clone(); stores(&mut w);
    println!("{} {} {} {} {}", while_loop(&v), for_loop(&v), own_list(v.clone()), more_than(&v), but_one(&v));
    println!("{} {} {} {}", last_one(&v), both(&v, 2, 1), bits_of([7i64; 1024], u64::MAX), top_bits([8i64; 16], u64::MAX));
    println!("{} {} {:?} {}", shifts(u64::MAX, -9, 37), rest(&v, 100), w, after_push(&mut w));
    println!("{} {} {} {}", sum_up(), to_n(9), signed(-3), asks(&v));
}
E
cat > "$tmp/good.txt" <<'E'
15 15 15 15 10
9 12 7 8
18302628885633695832 5 [0, 6, 10] 6
499500 9 0 15
E
said "$tmp/good.cl" > "$tmp/said"
while read -r fn kind n; do
  [ "$(count "$fn" "$kind" proved)" = "$n" ] && [ "$(count "$fn" "$kind" runtime_checked)" = 0 ] || { grep "^$fn " "$tmp/said"; fail "$fn: not all $n of $kind proved"; }
done <<'E'
while_loop bounds 1
while_loop overflow 1
for_loop bounds 1
own_list bounds 1
more_than bounds 3
but_one bounds 2
last_one bounds 1
last_one overflow 1
both bounds 2
bits_of bounds 1
bits_of shift 1
top_bits bounds 1
shifts shift 4
rest bounds 1
rest div_zero 1
stores bounds 4
after_push bounds 1
sum_up overflow 2
to_n overflow 1
signed overflow 1
asked bounds 1
asks requires 1
E
echo "ok   proved: loops, lengths, bits and shifts"
for how in "" --release; do
  "$clack" build $how -o "$tmp/good" "$tmp/good.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "good.cl $how"; }
  "$tmp/good" > "$tmp/out" && diff "$tmp/good.txt" "$tmp/out" || fail "good.cl $how prints something else"
  echo "ok   good.cl $how"
done

# A proved shift has no check in the C code, and one that is not has it.
cat > "$tmp/shift.cl" <<'E'
#[no_mangle]
pub extern "C" fn known(x: u64, k: u32) -> u64 { x >> (k & 63) }
#[no_mangle]
pub extern "C" fn open(x: u64, k: u32) -> u64 { x >> k }
fn main() { println!("{}", known(8, 1) + open(8, 2)); }
E
"$clack" build --no-cache --emit-facts "$tmp/facts.json" -o "$tmp/shift" "$tmp/shift.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "shift.cl"; }
for one in '"name":"known",.*"checks_kept":0,"checks_elided":1' '"name":"open",.*"checks_kept":1,"checks_elided":0'; do
  tr '{' '\n' < "$tmp/facts.json" | grep -q "$one" || { cat "$tmp/facts.json"; fail "shift.cl: not $one"; }
done
echo "ok   a proved shift is not checked"

# Each case: what is obliged there, and the function with what it is called with. `v` is a list of three.
cat > "$tmp/cases" <<'E'
bounds|fn f(v: &mut Vec<i64>) -> i64 { let mut t = 0i64; let mut i = 0usize; while i < v.len() { if i == 2 { v.pop(); } t ^= v[i]; i += 1; } t }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= v[i]; v.truncate(2); } t }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { let n = v.len(); let mut t = 0i64; for i in 0..n { t ^= v[i]; if i == 1 { v.clear(); v.push(1); } } t }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v.clear(); return v[0]; } 0 }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v.swap_remove(0); return v[2]; } 0 }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v.resize(1, 0); return v[2]; } 0 }|f(&mut v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v.remove(0); return v[2]; } 0 }|f(&mut v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { v = vec![1]; return v[2]; } 0 }|f(v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { *v = Vec::new(); return v[0]; } 0 }|f(&mut v)
bounds|fn f(mut v: Vec<i64>) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= v[i]; v = vec![9]; } t }|f(v)
bounds|fn cut(v: &mut Vec<i64>) { v.truncate(1); } fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { cut(&mut v); return v[2]; } 0 }|f(v)
bounds|fn cut(v: &mut Vec<i64>) { v.truncate(1); } fn f(v: &mut Vec<i64>) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= v[i]; cut(v); } t }|f(&mut v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { let r = &mut v; r.pop(); return v[2]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { match v { ref mut w => w.clear() } return v[0]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { let mut g = \|\| v.clear(); g(); return v[0]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { { let mut g: Box<dyn FnMut()> = Box::new(\|\| v.clear()); g(); } return v[0]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { let w = std::mem::take(&mut v); return v[w.len() - 3]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { let mut w = vec![1i64]; if v.len() > 2 { std::mem::swap(&mut v, &mut w); return v[1]; } 0 }|f(v)
bounds|fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { for _x in v.drain(..) {} return v[0]; } 0 }|f(v)
bounds|trait Own { fn first(&mut self) -> i64; } impl Own for Vec<i64> { fn first(&mut self) -> i64 { self.clear(); 0 } } fn f(mut v: Vec<i64>) -> i64 { if v.len() > 2 { Own::first(&mut v); return v[0]; } 0 }|f(v)
bounds|fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { return v[{ v.clear(); 2usize }]; } 0 }|f(&mut v)
bounds|fn f(v: Vec<i64>) -> i64 { if v.len() > 2 { let v = vec![1i64]; return v[2]; } 0 }|f(v)
bounds|fn f(v: Vec<i64>, i: usize) -> i64 { if i < v.len() { let i = i + 1; return v[i]; } 0 }|f(v, 2)
bounds|fn f(v: &[i64], w: &[i64]) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= w[i]; } t }|f(&v, &v[..1])
bounds|fn f(v: &[i64]) -> i64 { let mut t = 0i64; let mut i = 0usize; while i <= v.len() { t ^= v[i]; i += 1; } t }|f(&v)
bounds|fn f(v: &[i64]) -> i64 { let mut t = 0i64; for i in 0..=v.len() { t ^= v[i]; } t }|f(&v)
bounds|fn f(v: &[i64]) -> i64 { let mut t = 0i64; for i in 0..v.len() { t ^= v[i + 1]; } t }|f(&v)
bounds|fn f(v: &[i64], i: usize) -> i64 { if i < v.len() \|\| i > 5 { return v[i]; } 0 }|f(&v, 9)
bounds|fn f(v: &[i64], i: i64) -> i64 { if i < v.len() as i64 { return v[i as usize]; } 0 }|f(&v, -1)
bounds|fn f(v: &[i64], x: u64) -> i64 { let i = (x - 1) as i64; if i < 3 && v.len() > 2 { return v[i as usize]; } 0 }|f(&v, u64::MAX)
bounds|fn f(v: &[i64], i: usize) -> i64 { let j = i.wrapping_sub(1); if i < v.len() { return v[j]; } 0 }|f(&v, 0)
bounds|fn f(t: [i64; 1023], x: u64) -> i64 { t[((x >> 24) & 1023) as usize] }|f([0i64; 1023], u64::MAX)
bounds|fn f(v: &[i64], x: i64) -> i64 { if v.len() > 2 { return v[(x >> 2) as usize]; } 0 }|f(&v, -1)
overflow|fn f(a: usize) -> usize { 0usize - a }|f(1) as i64
overflow|fn f(v: &[i64]) -> usize { v.len() - 1 }|f(&v[..0]) as i64
overflow|fn f(x: u64) -> u64 { if x > 9223372036854775807u64 { return x + 9223372036854775807u64 + 1u64; } 0 }|f(u64::MAX) as i64
overflow|fn f(n: usize) -> usize { let mut i = 0usize; while i <= n { i += 9223372036854775808usize; } i }|f(usize::MAX) as i64
overflow|fn f(x: usize, y: usize) -> usize { x * y }|f(4294967296, 4294967296) as i64
shift|fn f(x: u64, s: u32) -> u64 { if s <= 64 { return x << s; } 0 }|f(1, 64) as i64
shift|fn f(x: i64, s: i64) -> i64 { if s < 64 { return x >> s; } 0 }|f(1, -1)
shift|fn f(x: u32, s: u32) -> u32 { x >> (s & 63) }|f(1, 32) as i64
E
n=0
while IFS= read -r case; do
  n=$((n + 1)); case=${case//\\|/@@}; kind=${case%%|*}; rest=${case#*|}; fn=${rest%|*}; call=${rest##*|}
  printf '%s\nfn main() { let mut v = vec![1i64, 2, 3]; v.reserve(1); println!("{}", %s); }\n' "${fn//@@/||}" "$call" | sed 's/||||/||/g' > "$tmp/bad.cl"
  said "$tmp/bad.cl" > "$tmp/said"
  [ "$(count f "$kind" runtime_checked)" -ge 1 ] || { cat "$tmp/bad.cl" "$tmp/said"; fail "case $n: no $kind left to check"; }
  for how in "" --release; do
    "$clack" build $how -o "$tmp/bad" "$tmp/bad.cl" > "$tmp/log" 2>&1 || { cat "$tmp/bad.cl" "$tmp/log"; fail "case $n $how is not built"; }
    code=0; { "$tmp/bad" > "$tmp/out" 2> "$tmp/err"; } 2> /dev/null || code=$?
    [ "$code" = 134 ] && grep -q 'panic: ' "$tmp/err" || { cat "$tmp/bad.cl" "$tmp/out" "$tmp/err"; fail "case $n $how: exit status $code, and no panic"; }
  done
done < "$tmp/cases"
echo "ok   $n programs that go wrong: nothing false is proved, and they panic, built both ways"

# `v[i] = x` is checked with the length that v has after x was worked out. Each line: what may not be proved, and panics when it is called so.
cat > "$tmp/late" <<'E'
fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] = { v.clear(); 7 }; } 0 }|f(&mut v)
fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] += { v.clear(); 7 }; } 0 }|f(&mut v)
fn f(vv: &mut Vec<Vec<i64>>) -> i64 { if vv.len() > 0 { vv[0] = { vv.clear(); vec![1i64] }; } 0 }|f(&mut vec![v.clone()])
fn f(vv: &mut Vec<[i64; 2]>) -> i64 { if vv.len() > 0 { vv[0][1] = { vv.clear(); 7 }; } 0 }|f(&mut vec![[1i64, 2]])
struct P { x: i64 } fn f(p: &mut Vec<P>) -> i64 { if p.len() > 0 { p[0].x = { p.clear(); 7 }; } 0 }|f(&mut vec![P { x: 1 }])
struct P { x: i64 } fn f(p: &mut Vec<P>) -> i64 { if p.len() > 0 { p[0].x += { p.clear(); 7 }; } 0 }|f(&mut vec![P { x: 1 }])
fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] = { *v = Vec::new(); 7 }; } 0 }|f(&mut v)
fn cut(v: &mut Vec<i64>) -> i64 { v.clear(); 7 } fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] = cut(v); } 0 }|f(&mut v)
fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] = if v[0] == 1 { v.clear(); 7 } else { 8 }; } 0 }|f(&mut v)
fn f(v: &mut Vec<i64>) -> i64 { if v.len() > 2 { v[2] = match v.pop() { Some(x) => x, None => 0 }; } 0 }|f(&mut v)
fn f(v: &mut Vec<i64>) -> i64 { let mut i = 0usize; while i < v.len() { v[i] = { v.truncate(1); 7 }; i += 1; if v.len() > 1 { return 1; } v[0] = 1; if i < v.len() { return 2; } v.push(1); v[1] = { v.pop(); 7 }; } 0 }|f(&mut v)
E
n=0
while IFS= read -r case; do
  n=$((n + 1)); fn=${case%|*}; call=${case##*|}
  printf '%s\nfn main() { let mut v = vec![1i64, 2, 3]; v.reserve(1); println!("{}", %s); }\n' "$fn" "$call" > "$tmp/late.cl"
  said "$tmp/late.cl" > "$tmp/said"
  [ "$(count f bounds runtime_checked)" -ge 1 ] || { cat "$tmp/late.cl" "$tmp/said"; fail "late $n: every index is called proved"; }
  printf '#[never_panics] %s\nfn main() { let mut v = vec![1i64, 2, 3]; v.reserve(1); println!("{}", %s); }\n' "${fn#"${fn%%fn f(*}"}" "$call" > "$tmp/never.cl"
  sed -i.bak "1s/^/$(printf '%s' "${fn%%fn f(*}" | sed 's/[&/\]/\\&/g')/" "$tmp/never.cl"
  if "$clack" verify --strict "$tmp/never.cl" > "$tmp/log" 2>&1; then cat "$tmp/never.cl" "$tmp/log"; fail "late $n: verify --strict takes it"; fi
  grep -q CL5011 "$tmp/log" || { cat "$tmp/never.cl" "$tmp/log"; fail "late $n: no CL5011"; }
  for how in "" --release; do
    "$clack" build $how -o "$tmp/late.x" "$tmp/late.cl" > "$tmp/log" 2>&1 || { cat "$tmp/late.cl" "$tmp/log"; fail "late $n $how is not built"; }
    code=0; { "$tmp/late.x" > "$tmp/out" 2> "$tmp/err"; } 2> /dev/null || code=$?
    [ "$code" = 134 ] && grep -q 'panic: index out of bounds' "$tmp/err" || { cat "$tmp/late.cl" "$tmp/out" "$tmp/err"; fail "late $n $how: exit status $code, and no panic"; }
  done
done < "$tmp/late"
echo "ok   $n stores whose value changes the list first: not proved, CL5011 in #[never_panics], and they panic, built both ways"
# What changes no list keeps the proof.
cat > "$tmp/kept.cl" <<'E'
struct P { x: i64 }
#[never_panics] fn plain(v: &mut Vec<i64>, w: &Vec<i64>, k: i64) { if v.len() > 2 && w.len() > 2 { v[2] = k; v[1] = { let y = w[2]; y ^ k }; v[0] = if k > 3 { w[0] } else { v[1] ^ 1 }; v[0] ^= w.len() as i64; v[1] = k.wrapping_add(3); } }
#[never_panics] fn nested(v: &mut Vec<Vec<i64>>, p: &mut Vec<P>, row: Vec<i64>) { if v.len() > 1 && p.len() > 0 { v[0] = row; v[1] = vec![0i64; 3]; p[0] = P { x: 5 }; p[0].x = 6; } }
fn main() {
    let w = vec![1i64, 2, 3]; let mut v = w.clone(); plain(&mut v, &w, 9);
    let mut vv = vec![w.clone(), w.clone()]; let mut p = vec![P { x: 1 }]; nested(&mut vv, &mut p, w.clone());
    println!("{:?} {:?} {}", v, vv, p[0].x);
}
E
"$clack" verify --strict "$tmp/kept.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "a store of a plain value is not proved any more"; }
[ "$("$clack" run "$tmp/kept.cl")" = "[2, 12, 9] [[1, 2, 3], [0, 0, 0]] 6" ] || fail "kept.cl prints something else"
echo "ok   stores that change no list are still proved"

cat > "$tmp/narrow.cl" <<'E'
fn f(a: u32, b: u32) -> usize { a as usize + b as usize }
fn main() { println!("{}", f(1, 1)); }
E
said "$tmp/narrow.cl" > "$tmp/said"; [ "$(count f overflow proved)" = 1 ] || fail "a sum of two u32 fits into 64 bits"
said "$tmp/narrow.cl" --target wasm32-wasi > "$tmp/said"; [ "$(count f overflow runtime_checked)" = 1 ] || fail "usize has 32 bits on wasm32"
echo "ok   usize of 32 bits on wasm32"
