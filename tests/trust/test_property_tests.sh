#!/usr/bin/env bash
# Tests with parameters: values are made of every type, a failure becomes small and can be repeated, `requires` aims, contracts are tests.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-$root/build/clack}"
W=$(mktemp -d "${TMPDIR:-/tmp}/clack-property.XXXXXX"); trap 'rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache" CLACK_BACKTRACE=0
fail() { echo "FAIL property tests: $*" >&2; exit 1; }
cd "$W"
has() { case "$out" in *"$1"*) ;; *) fail "expected '$1' in: $out";; esac; }

cat > good.cl <<'E'
use std::collections::{HashMap, HashSet, BTreeMap, BTreeSet, VecDeque, BinaryHeap};
#[derive(Debug, Clone, PartialEq, Eq, Hash)] enum Tree { Leaf(String), Node(Box<Tree>, Box<Tree>) }
#[derive(Debug, Clone, PartialEq)] enum Shape { Dot, Circle(f64), Rect { w: u32, h: u32 }, Group(Vec<Shape>) }
struct NoDerive { id: u32, tags: Vec<String>, at: Option<(i8, bool)> }
struct Even { half: i64 }
impl Drop for NoDerive { fn drop(&mut self) { assert!(self.id >= 0); } }
fn size(t: &Tree) -> usize { match t { Tree::Leaf(_) => 1, Tree::Node(a, b) => size(a) + size(b) } }
fn main() {}
#[test] fn small_ints(a: u8, b: i8, c: u16, d: i16, e: u32, f: i32) { assert!(a as i64 + b as i64 + c as i64 + d as i64 + e as i64 + f as i64 != i64::MAX); }
#[test] fn large_ints(a: u64, b: i64, c: usize, d: isize, e: u128, f: i128) { assert!(a >= 0 && c >= 0 && e >= 0 && (b as i128) != i128::MAX && (d as i128) != i128::MIN && f == f); }
#[test] fn floats(x: f64, y: f32) { assert!(x.is_nan() || x == x); assert!(y.is_nan() || y == y); }
#[test] fn texts(s: String, t: &str, c: char) { let u = format!("{}{}{}", s, t, c); assert_eq!(u.len(), s.len() + t.len() + c.len_utf8()); assert_eq!(u.chars().count(), s.chars().count() + t.chars().count() + 1); }
#[test] fn lists(v: Vec<i32>, w: &Vec<Vec<u8>>, x: &[i64], y: [u8; 4]) { let mut s = v.clone(); s.sort(); assert_eq!(s.len(), v.len()); assert_eq!(y.len(), 4); assert!(w.len() + x.len() < 100000); }
#[test] fn maps(a: HashMap<String, i32>, b: BTreeMap<i32, String>, c: HashMap<u16, Vec<u8>>) { let mut last: Option<i32> = None; for (k, _) in b.iter() { if let Some(l) = last { assert!(l < *k); } last = Some(*k); } for (k, v) in a.iter() { assert_eq!(a.get(k), Some(v)); } assert!(c.len() <= 65536); }
#[test] fn sets(a: HashSet<u16>, b: BTreeSet<u8>, c: VecDeque<i32>, d: BinaryHeap<i32>) { for x in a.iter() { assert!(a.contains(x)); } assert!(b.len() <= 256 && c.len() + d.len() < 100000); }
#[test] fn either(o: Option<String>, r: Result<u8, String>, t: (i32, String, bool)) { if let Some(x) = &o { assert!(x.len() < 100000); } match r { Ok(n) => assert!(n <= 255), Err(e) => assert!(e.len() < 100000) } assert!(t.0 != 0 || t.1.len() < 100000 || t.2); }
#[test] fn trees(t: Tree, l: Vec<Tree>) { assert!(size(&t) >= 1); assert_eq!(l.clone(), l); }
#[test] fn shapes(s: Shape) { let t = s.clone(); if let Shape::Rect { w, h } = &t { assert!(*w as u64 + *h as u64 <= 2 * 4294967295u64); } }
#[test] fn own(a: NoDerive, b: &NoDerive) { assert!(a.tags.len() + b.tags.len() < 100000); }
#[test] fn even(e: Even) requires { e.half > -1000 && e.half < 1000 } { assert_eq!(e.half * 2 % 2, 0); }
#[test] fn two_bools(a: bool, b: bool) { assert_eq!(a && b, b && a); }
#[test] fn stock(n: u32, stock: u32) requires { n <= stock } { assert!(stock - n <= stock); }
#[test] fn narrow(a: i64, b: i64, c: i64) requires { a < b && b < c && c < a + 4 && a >= 100 } { assert!(c - a <= 3); }
#[test] fn lengths(v: Vec<u8>, i: usize, s: &str) requires { i < v.len() && v.len() <= 9 && !s.is_empty() } { assert!(v[i] as usize + s.len() > 0); }
#[test] fn result(x: u8) -> Result<(), String> { if x as u32 > 255 { return Err("no".to_string()); } Ok(()) }
#[test] #[should_panic(expected = "always")] fn boom(x: u8) { panic!("always {}", x); }
E
out="$("$clack" test good.cl 2>&1)" || fail "$out"
has '18 passed; 0 failed'; has 'PASS two_bools ('; has 'all 4 inputs)'; has 'all 256 inputs)'; has '256 cases)'
out="$("$clack" test good.cl -- --cases 1500 --seed 9 2>&1)" || fail "$out"; has '18 passed; 0 failed'; has '1500 cases)'
echo 'ok   values of every type'

cat > bad.cl <<'E'
#[derive(Debug, Clone)] enum Shape { Dot, Circle(f64), Group(Vec<Shape>) }
#[derive(Debug, Clone)] struct Item { id: u32, name: String, tags: Vec<String> }
fn double(x: i32) -> i32 { x + x }
fn unique(v: &Vec<i32>) -> Vec<i32> { let mut w = v.clone(); w.sort(); w.dedup(); w }
fn main() {}
#[test] fn overflow(x: i32) { assert!(double(x) != 1); }
#[test] fn list(v: Vec<i32>) { assert_eq!(unique(&v).len(), v.len()); }
#[test] fn total(v: Vec<Vec<u8>>) { let mut t = 0u64; for a in v.iter() { for b in a.iter() { t += *b as u64; } } assert!(t < 300); }
#[test] fn word(i: Item) { assert!(i.name != "zeppelin"); }
#[test] fn number(x: u64) { assert!(x != 48271953); }
#[test] fn shape(s: Shape) { if let Shape::Group(g) = &s { assert!(g.len() < 3); } }
#[test] fn nan(x: f64) { assert!(x == x); }
#[test] fn index(v: Vec<u8>) { if v.len() > 4 { let i = v.len(); assert!(v[i] == 0); } }
#[test] fn exits(x: u16) { if x > 500 { std::process::exit(7); } }
#[test] fn gives_error(x: u8) -> Result<(), String> { if x > 100 { Err(format!("{} is too much", x)) } else { Ok(()) } }
#[test] #[should_panic] fn not_always(x: u8) { assert!(x == 77); }
#[test] fn prints(x: u8) { println!("saw {}", x); assert!(x < 9); }
#[test] fn hopeless(x: u64) requires { x ^ 99 == 81723981723 } { assert!(x > 0); }
#[test] fn plain() { println!("a line"); assert!(1 > 2); }
E
out="$("$clack" test bad.cl 2>&1 || true)"
has '0 passed; 14 failed'
has '    x = 1073741824'; has 'integer overflow in i32 add'
has '    v = [0, 0]'; has 'name: "zeppelin", tags: [] }'; has '    x = 48271953'; has '    s = Group([Dot, Dot, Dot])'; has '    x = NaN'
has '    v = [0, 0, 0, 0, 0]'; has '    x = 501'; has 'it ended the program with code 7'; has '    x = 101'; has '101 is too much'
has '    x = 77'; has 'it did not panic'; has 'saw 9'; has '    x = 9'; has 'a line'
has 'made inputs met `requires`, and 256 are wanted: this says nothing about the test.'
echo 'ok   failures become small'

# The command that is printed for each repeats it, with the same values.
echo "$out" | sed -n 's/^  again: clack test //p' > again; [ "$(wc -l < again | tr -d ' ')" = 12 ] || fail "again: $(cat again)"
while read -r line; do
    # shellcheck disable=SC2086
    one="$("$clack" test $line 2>&1 || true)"
    values="$(echo "$one" | grep -E '^    [a-z]+ = ')"; [ -n "$values" ] || fail "repeats nothing: $line: $one"
    case "$out" in *"$values"*) ;; *) fail "other values: $line: $one";; esac
    case "$one" in *'0 passed; 1 failed'*) ;; *) fail "does not fail again: $line: $one";; esac
done < again
token="$(sed -n 's/.* overflow --exact --replay //p' again)"
sed 's/x + x }/x.wrapping_add(x) }/' bad.cl > fixed.cl
out="$("$clack" test fixed.cl -- overflow --exact --replay "$token" 2>&1)" || fail "a repaired one: $out"; has '1 passed; 0 failed'
out="$("$clack" test bad.cl -- number --exact --replay "$token" 2>&1 || true)"; has 'this token is for other parameters'
out="$("$clack" test bad.cl -- number --exact --replay what 2>&1 || true)"; has 'not a token'
out="$("$clack" test bad.cl -- --replay "$token" 2>&1 || true)"; has 'for one test that has parameters'
a="$("$clack" test bad.cl -- total --seed 3 2>&1 | grep again || true)"; b="$("$clack" test bad.cl -- total --seed 3 2>&1 | grep again || true)"; [ "$a" = "$b" ] || fail "the same seed, another result: $a / $b"
echo 'ok   a failure is repeated by its command'

# Searching for a time.
cat > rare.cl <<'E'
fn main() {}
#[test] fn rare(a: u32, b: u32) { assert!(!(a % 97 == 13 && b % 89 == 7)); }
#[test] fn holds(a: u32) { assert!(a >= 0); }
E
out="$("$clack" test rare.cl -- --fuzz 2 2>&1 || true)"; has 'FAIL rare'; has 'PASS holds'; has '    b = '
echo 'ok   --fuzz'

# What cannot be made is said where it is written.
printf 'fn main() {}\n#[test] fn t(f: std::fs::File) {}\n' > no.cl
out="$("$clack" test no.cl 2>&1 || true)"; has 'no value of type `File` can be made for `f`'; has 'no.cl:2'
printf 'fn main() {}\n#[test] fn t<T>(x: T) {}\n' > no.cl
out="$("$clack" test no.cl 2>&1 || true)"; has 'a test cannot be generic'

cat > con.cl <<'E'
struct Till { cash: i64, notes: u32 }
impl Till {
    fn pay(&mut self, n: i64) -> i64 requires { n >= 0 && n <= self.cash } ensures { result >= 0 } { self.cash = self.cash - n; self.cash }
    fn count(&self, n: u32) -> u32 requires { n <= self.notes } ensures { result < 1000000 } { self.notes - n }
}
fn clamp(x: i64, lo: i64, hi: i64) -> i64 requires { lo <= hi } ensures { result >= lo && result <= hi } { if x < lo { lo } else if x > hi { hi } else { x } }
fn take(n: u32, stock: u32) -> u32 requires { n <= stock } ensures { result <= stock } { stock - n }
fn mid(a: i32, b: i32) -> i32 requires { a <= b } ensures { result >= a && result <= b } { (a + b) / 2 }
fn joined(a: &str, b: String) -> String ensures { result.len() == a.len() + b.len() } { format!("{}{}", a, b) }
fn of_file(f: std::fs::File) -> u32 ensures { result > 0 } { 1 }
fn never(x: u64) -> u64 requires { x ^ 5 == 700000000007 } ensures { result ^ 5 == 700000000007 } { x }
fn helper(x: i64) -> i64 { if x == 12345 { panic!("not this one") } else { x } }
fn calls(x: i64) -> i64 requires { x > 0 && x < 100000 } ensures { result >= 0 } { helper(x); 1 }
fn main() { println!("{} {} {}", clamp(1, 2, 3), take(1, 2), mid(1, 2)); }
E
out="$("$clack" test --contracts con.cl 2>&1 || true)"
has 'PROVED clamp'; has 'PASS take ('; has 'PASS joined ('; has 'PASS Till::pay ('; has 'FAIL mid ('; has 'FAIL Till::count ('; has 'self = Till { cash: 0, notes: 1000000 }'
has 'SKIPPED of_file: no value of type `File` can be made for `f`'; has 'FAIL never ('; has 'FAIL calls ('; has '    x = 12345'; has '3 passed; 4 failed; 1 proved; 1 skipped'
has 'again: clack test con.cl --contracts -- mid --exact --replay'
out="$("$clack" test --contracts con.cl -- clamp take 2>&1)" || fail "$out"; [ "$out" = 'PROVED clamp
1 passed; 0 failed; 1 proved (1 unchanged, not run again)' ] || fail "again: $out"
out="$("$clack" test con.cl 2>&1)"; [ "$out" = '0 passed; 0 failed' ] || fail "contracts are only tests with --contracts: $out"
echo 'ok   contracts'

# Side by side, in order; and one that is marked runs with no other beside it.
{ echo 'fn main() {}'; for i in 1 2 3 4 5 6 7 8; do echo "#[test] fn t$i() { std::thread::sleep(std::time::Duration::from_millis($((900 - i * 100)))); println!(\"$i\"); }"; done; } > many.cl
"$clack" test many.cl -- --list > /dev/null; at="$(python3 -c 'import time; print(time.time())')"
out="$("$clack" test many.cl -- --test-threads 8 --nocapture)"; took="$(python3 -c "import time; print(int((time.time() - $at) * 1000))")"
[ "$(echo "$out" | grep -E '^[0-9]$' | tr -d '\n')" = 12345678 ] || fail "order: $out"; [ "$took" -lt 3400 ] || fail "not side by side: $took ms"
# A float becomes the lowest whole number that fails, not a text of 300 digits.
printf '#[test] fn big(x: f64) { assert!(!(x > 1.5e10)); }\nfn main() {}\n' > "$W/float.cl"
"$clack" test "$W/float.cl" > "$W/float.out" 2>&1 && { echo "FAIL a float above"; exit 1; }
grep -q '^    x = 15000000001.0$' "$W/float.out" || { cat "$W/float.out"; echo "FAIL the simplest float"; exit 1; }
echo 'property tests ok'
