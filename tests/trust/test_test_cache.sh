#!/usr/bin/env bash
# `clack test` runs a test again when anything it can reach has changed, and only then.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-$root/build/clack}"
W=$(mktemp -d "${TMPDIR:-/tmp}/clack-testcache.XXXXXX"); trap 'rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache" CLACK_BACKTRACE=0
fail() { echo "FAIL test cache: $*" >&2; exit 1; }
cd "$W"; mkdir -p p/src p/packs/unit/src
cat > p/clack.toml <<'E'
[package]
name = "p"
version = "0.1.0"
entry = "src/main.cl"

[features]
extra = []

[dependencies]
unit = { path = "packs/unit" }
E
printf '[package]\nname = "unit"\nversion = "1.0.0"\nentry = "src/lib.cl"\n' > p/packs/unit/clack.toml
echo 'pub fn five() -> i64 { 5 }' > p/packs/unit/src/lib.cl
echo -n 'some text' > p/src/data.txt
cat > p/src/deep.cl <<'E'
pub fn a(x: i64) -> i64 { b(x) + 1 }
fn b(x: i64) -> i64 { c(x) + 1 }
fn c(x: i64) -> i64 { x + 1 }
E
cat > p/src/main.cl <<'E'
mod deep;
const LIMIT: i64 = 10;
static NAMES: [&str; 2] = ["one", "two"];
struct Pair { x: i32, y: i64 }
trait Area { fn area(&self) -> i64; fn twice(&self) -> i64 { self.area() * 2 } }
impl Area for Pair { fn area(&self) -> i64 { self.x as i64 * self.y } }
fn largest<T: PartialOrd + Copy>(v: &[T]) -> T { let mut m = v[0]; for x in v.iter() { if *x > m { m = *x; } } m }
macro_rules! add_two { ($x:expr) => { $x + 2 }; }
enum Kind { A, B(i64) }
impl Kind { fn n(&self) -> i64 { match self { Kind::A => 0, Kind::B(n) => *n } } }
fn extra() -> i64 { if cfg!(feature = "extra") { 1 } else { 0 } }
fn main() { println!("{}", deep::a(1)); }
#[test] fn callee() { assert!(deep::a(1) < 1000); }
#[test] fn constant() { assert!(LIMIT < 1000); }
#[test] fn fixed() { assert!(NAMES[0].len() < 1000); }
#[test] fn layout() { let p = Pair { x: 1, y: 2 }; assert!(std::mem::size_of::<Pair>() < 1000 && p.y < 1000 && p.x < 1000); }
#[test] fn generic() { assert!(largest(&[1, 2, 3]) < 1000); }
#[test] fn by_trait() { let p: Box<dyn Area> = Box::new(Pair { x: 1, y: 2 }); assert!(p.twice() < 1000); }
#[test] fn by_macro() { assert!(add_two!(1) < 1000); }
#[test] fn package() { assert!(unit::five() < 1000); }
#[test] fn environment() { assert!(env!("CACHE_WORD").len() < 1000); }
#[test] fn included() { assert!(include_str!("data.txt").len() < 1000); }
#[test] fn an_enum() { assert!(Kind::B(3).n() + Kind::A.n() < 1000); }
#[test] fn feature() { assert!(extra() < 1000); }
#[test] fn closure() { let k = 3; let f = |x: i64| x + k; assert!(f(1) < 1000); }
#[test] fn given(x: i32) { assert!((x as i64 + deep::a(1)) < 1000000000000); }
#[test] fn own_text() { assert!("abc".len() < 1000); }
E
export CACHE_WORD=first
run() { (cd p && "$clack" test "$@" 2>&1) || true; }
ran() { run "$@" | awk '/^(PASS|FAIL) / { printf "%s ", $2 }'; }
all='callee constant fixed layout generic by_trait by_macro package environment included an_enum feature closure given own_text '
[ "$(ran)" = "$all" ] || fail "first run: $(run | tail -20)"
[ "$(run)" = '15 passed; 0 failed (15 unchanged, not run again)' ] || fail "nothing changed: $(run)"

edit() {  # edit <name of the case> <file> <old> <new> <tests that run again>
    cp "p/$2" keep; python3 - "p/$2" "$3" "$4" <<'P'
import sys
p, a, b = sys.argv[1:]; s = open(p).read(); assert s.count(a) >= 1, (p, a); open(p, 'w').write(s.replace(a, b, 1))
P
    local got; got="$(ran)"; [ "$got" = "$5" ] || fail "$1: ran '$got', expected '$5'"
    [ -z "$(ran)" ] || fail "$1: runs again without a change"
    cp keep "p/$2"; [ -z "$(ran)" ] || fail "$1: the version before was forgotten"
    echo "ok   $1"
}
edit 'a function that others call'  src/deep.cl 'x + 1 }' 'x + 7 }' 'callee given '
edit 'one three calls down'         src/deep.cl 'fn c(x: i64) -> i64 { x + 1 }' 'fn c(x: i64) -> i64 { x + 2 }' 'callee given '
edit 'a const'                      src/main.cl 'LIMIT: i64 = 10' 'LIMIT: i64 = 11' 'constant '
edit 'a static'                     src/main.cl '"one", "two"' '"three", "two"' 'fixed '
edit 'a field of a struct'          src/main.cl 'x: i32, y: i64 }' 'x: i16, y: i64 }' 'layout by_trait '
edit 'a generic function'           src/main.cl 'if *x > m' 'if *x < m' 'generic '
edit 'the body of an impl'          src/main.cl 'self.x as i64 * self.y' 'self.x as i64 + self.y' 'by_trait '
edit 'a method of the trait'        src/main.cl 'self.area() * 2' 'self.area() * 3' 'by_trait '
edit 'a macro'                      src/main.cl '=> { $x + 2 }' '=> { $x + 3 }' 'by_macro '
edit 'a package'                    packs/unit/src/lib.cl '{ 5 }' '{ 6 }' 'package '
edit 'a file for include_str!'      src/data.txt 'some' 'other' 'included '
edit 'a match'                      src/main.cl 'Kind::A => 0' 'Kind::A => 4' 'an_enum '
edit 'a closure'                    src/main.cl '|x: i64| x + k' '|x: i64| x - k' 'closure '
edit 'the test itself'              src/main.cl '"abc".len() < 1000' '"abcd".len() < 1000' 'own_text '
edit 'only a comment'               src/main.cl 'fn main()' '// a line more
fn main()' ''
export CACHE_WORD=other; [ "$(ran)" = 'environment ' ] || fail "env!: $(ran)"
export CACHE_WORD=first; [ -z "$(ran)" ] || fail 'env! as before'
case "$(ran --features extra)" in *'feature '*) ;; *) fail "a feature";; esac
[ "$(ran --no-cache)" = "$all" ] || fail '--no-cache does not run all'
[ "$(run -- callee constant)" = '2 passed; 0 failed (2 unchanged, not run again)' ] || fail 'named tests'
[ "$(ran -- given --cases 300)" = 'given ' ] || fail 'more cases than before'
[ -z "$(ran -- given --cases 20)" ] || fail 'fewer cases than before'
[ "$(ran -- given --seed 4)" = 'given ' ] || fail 'another seed'
[ "$(ran -- callee --nocapture)" = 'callee ' ] || fail '--nocapture wants what it prints'
echo 'ok   options'

# What can be otherwise next time runs next time, and what failed is not kept.
cat > o.cl <<'E'
use std::collections::HashMap;
use std::hash::{Hash, Hasher, DefaultHasher};
use std::sync::{Arc, Mutex};
extern "C" { #[axiom] fn abs(x: i32) -> i32; }
struct Loud; impl Drop for Loud { fn drop(&mut self) { let _ = std::fs::metadata("x"); } }
fn through(x: i32) -> bool { std::env::var("NOT_SET").is_err() && x > 0 }
fn main() {}
#[test] fn file() { assert!(std::fs::read_to_string("o.cl").is_ok()); }
#[test] fn env_var() { assert!(through(1)); }
#[test] fn clock() { let t = std::time::Instant::now(); assert!(t.elapsed().as_secs() < 1000); }
#[test] fn thread() { let h = std::thread::spawn(|| 1); assert!(h.join().unwrap() == 1); }
#[test] fn process() { assert!(std::process::id() > 0); }
#[test] fn c_function() { assert!(unsafe { abs(-1) } == 1); }
#[test] fn hash() { let mut h = DefaultHasher::new(); 5u32.hash(&mut h); let _ = h.finish(); }
#[test] fn in_drop() { let _l = Loud; }
#[test] fn socket() { let _ = std::net::TcpListener::bind("256.0.0.1:0"); }
#[test] fn sha_of_file() { let _ = std::fs::read("o.cl"); }
#[test] fn wrong() { assert!(1 > 2); }
#[test] #[should_panic(expected = "line")] fn panics() { panic!("line"); }
#[test] fn map() { let mut m = HashMap::new(); m.insert("a", 1); assert_eq!(m["a"], 1); }
#[test] fn counted() { let a = Arc::new(5); let b = a.clone(); assert_eq!(*a + *b, 10); }
#[test] fn locked() { let m = Mutex::new(1); *m.lock().unwrap() += 1; assert_eq!(*m.lock().unwrap(), 2); }
E
names() { "$clack" test o.cl 2>&1 | awk '/^(PASS|FAIL) / { printf "%s ", $2 }' || true; }
first="$(names)"; again="$(names)"
for t in file env_var clock thread process c_function hash in_drop socket sha_of_file wrong; do
    case " $again" in *" $t "*) ;; *) fail "$t was not run again: $again";; esac
done
for t in panics map counted; do case " $again" in *" $t "*) fail "$t was run again without need";; esac; done
echo 'ok   what looks outside runs every time'

# Each function of the runtime is known here: it depends on nothing, only looks, or is one of these that reach outside. One that is missing
# makes tests run again and again, and nobody would see it.
python3 - "$root" <<'PY' || fail 'say in compiler/testcache.c what these are, or here that they reach outside'
import re, sys
source = open(sys.argv[1] + '/compiler/testcache.c').read(); known = []
for name in 'depends_on_nothing', 'only_looks':
    at = source.index('static bool ' + name); known += re.findall(r'"([^"]+)"', source[at:source.index('NULL}', at)])
known += ['clack_fs_*', 'clack_http_*', 'clack_io_*', 'clack_ipc_*', 'clack_net_*', 'clack_proc_*', 'clack_term_*', 'clack_test_*', 'clack_env_set_var',
          'clack_sha256_file', 'clack_rt_init', 'clack_bench_main', 'clack_check_main', 'clack_wait_fd']
runtime = set(re.findall(r'\b((?:clack|CLACK)_\w+)\b\s*\(', open(sys.argv[1] + '/runtime/clack_rt.h').read()))
new = sorted(x for x in runtime if not any(x.startswith(k[:-1]) if k[-1] == '*' else x == k for k in known))
if new: print(*new); sys.exit(1)
PY
cat > w.cl <<'E'
use std::Json;
use std::collections::HashMap;
#[test] fn numbers() { let n: i64 = 7; let b: u8 = 9; assert_eq!(format!("{} {} {:>4} {}", n, b, n, 1.5), "7 9    7 1.5"); }
#[test] fn parts() { let s = "a b,c"; assert_eq!(s.split(',').count(), 2); assert_eq!(s.split_whitespace().last(), Some("b,c")); assert_eq!("x\ny".lines().count(), 2); }
#[test] fn many() { let mut m: HashMap<i64, i64> = HashMap::new(); for i in 0..50 { *m.entry(i % 7).or_insert(0) += 1; } assert_eq!(m.len(), 7); }
#[test] fn bits() { let x: u64 = 40; assert_eq!(x.count_ones() + x.leading_zeros() + x.trailing_zeros(), 63); }
#[test] fn json() { let j = std::json::parse("{\"a\": [1, 2.5]}").unwrap(); j.set("b", Json::int(3)); assert_eq!(std::json::stringify(j), "{\"a\":[1,2.5],\"b\":3}"); }
fn main() {}
E
"$clack" test w.cl > w.out 2>&1 || { cat w.out; fail 'everyday things'; }
"$clack" test w.cl > w.out 2>&1; grep -q '(5 unchanged' w.out || { "$clack" test -v w.cl 2>&1 | grep 'every time'; fail 'everyday things were run again without need'; }
echo 'ok   every function of the runtime is known, and everyday things run once'

# A runtime that was changed.
mkdir r; cp -R "$root/runtime" r/
printf '#[test] fn t() { assert!(1 < 2); }\nfn main() {}\n' > t.cl
one() { CLACK_ROOT_DIR="$W/r" "$clack" test t.cl 2>&1 | grep -c '^PASS' || true; }
[ "$(one)" = 1 ] || fail 'own runtime'; [ "$(one)" = 0 ] || fail 'own runtime, again'
printf '\nint clack_not_used;\n' >> r/runtime/clack_rt.c; [ "$(one)" = 1 ] || fail 'a changed runtime'

# Nothing is compiled when nothing is left to run: a C compiler that cannot compile is not noticed.
"$clack" test t.cl > /dev/null
[ "$("$clack" test t.cl)" = '1 passed; 0 failed (1 unchanged, not run again)' ] || fail 'one file'
[ "$("$clack" test t.cl --json)" = '{"schema_version":"1.0.0","tests":[{"name":"t","status":"PASS","duration_ns":0,"unchanged":true}],"passed":1,"failed":0,"unchanged":1}' ] || fail "json: $("$clack" test t.cl --json)"
"$clack" cache gc > /dev/null; [ -z "$(find cache -name 'ts[tl]-*')" ] || fail 'clack cache gc leaves what tests keep'
[ -z "$(find cache/runs -name '*.plan*' 2>/dev/null)" ] || fail 'a plan was left behind'

# What runs before main runs before each test, and counts for each.
cat > s.cl <<'E'
fn early(x: i64) -> i64 { x + 1 }
extern "C" fn begin() { assert!(early(1) < 1000); }
#[cfg_attr(target_os = "macos", link_section = "__DATA,__mod_init_func")] #[cfg_attr(target_os = "linux", link_section = ".init_array")] #[used]
static BEGIN: extern "C" fn() = begin;
fn main() {}
#[test] fn one() { assert!(1 < 2); }
E
if "$clack" test s.cl > /dev/null 2>&1; then
    [ "$("$clack" test s.cl)" = '1 passed; 0 failed (1 unchanged, not run again)' ] || fail "before main: $("$clack" test s.cl -v 2>&1)"
    sed 's/x + 1/x + 2/' s.cl > s2 && mv s2 s.cl; [ "$("$clack" test s.cl | grep -c '^PASS')" = 1 ] || fail 'what runs before main was changed'
    sed 's/assert!(early(1) < 1000);/let _ = std::fs::metadata("x");/' s.cl > s2 && mv s2 s.cl; "$clack" test s.cl > /dev/null; [ "$("$clack" test s.cl | grep -c '^PASS')" = 1 ] || fail 'what runs before main looks outside'
else echo "note: no function before main here"; fi
# A value that is made when it is first needed.
cat > l.cl <<'E'
use std::sync::OnceLock;
static ONCE: OnceLock<String> = OnceLock::new();
fn word() -> &'static String { ONCE.get_or_init(|| "abc".to_string()) }
fn main() {}
#[test] fn once() { assert!(word().len() < 100); }
#[test] fn table() { let t: &[&str] = &["a", "b"]; assert!(t.len() < 100); }
E
"$clack" test l.cl > /dev/null || fail 'l.cl'
sed 's/"abc"/"abcd"/' l.cl > l2 && mv l2 l.cl; "$clack" test l.cl | grep 'once' > /dev/null || fail 'what a OnceLock is made of was changed'
echo 'ok   what runs before main'
# Only what the tests that are left reach is compiled, by whatever way it is reached. Nothing may be missing from it: then everything is.
cat > few.cl <<'E'
use std::collections::HashMap;
use std::sync::{Arc, Mutex, OnceLock};
trait Named { fn name(&self) -> String; fn twice(&self) -> String { format!("{}{}", self.name(), self.name()) } }
struct A { n: i64 } struct B { s: String, inner: Vec<A> }
impl Named for A { fn name(&self) -> String { format!("a{}", self.n) } }
impl Named for B { fn name(&self) -> String { let mut t = self.s.clone(); for a in self.inner.iter() { t.push_str(&a.name()); } t } }
impl Drop for B { fn drop(&mut self) { SEEN.lock().unwrap().push(self.s.clone()); } }
static SEEN: Mutex<Vec<String>> = Mutex::new(Vec::new());
static WORDS: OnceLock<HashMap<String, i64>> = OnceLock::new();
const NAMES: [&str; 2] = ["x", "y"];
enum Shape { Dot, Line(i64), Many(Vec<Shape>) }
fn long(s: &Shape) -> i64 { match s { Shape::Dot => 0, Shape::Line(n) => *n, Shape::Many(v) => v.iter().map(|x| long(x)).sum() } }
fn words() -> &'static HashMap<String, i64> { WORDS.get_or_init(|| { let mut m = HashMap::new(); for (i, n) in NAMES.iter().enumerate() { m.insert(n.to_string(), i as i64); } m }) }
fn apply(f: fn(i64) -> i64, x: i64) -> i64 { f(x) }
fn next(x: i64) -> i64 { x + 1 }
fn main() {}
#[test] fn plain() { assert!(1 + 1 == 2); }
#[test] fn dynamic() { let v: Vec<Box<dyn Named>> = vec![Box::new(A { n: 1 }), Box::new(B { s: "b".to_string(), inner: vec![A { n: 2 }] })]; let t: Vec<String> = v.iter().map(|x| x.twice()).collect(); assert_eq!(t.join(","), "a1a1,ba2ba2"); }
#[test] fn dropped() { { let _b = B { s: "gone".to_string(), inner: vec![] }; } assert_eq!(SEEN.lock().unwrap().join(""), "gone"); }
#[test] fn once() { assert_eq!(words()["y"], 1); }
#[test] fn shapes() { assert_eq!(long(&Shape::Many(vec![Shape::Line(3), Shape::Dot, Shape::Many(vec![Shape::Line(4)])])), 7); }
#[test] fn pointer() { assert_eq!(apply(next, 4), 5); }
#[test] fn threads() { let n = Arc::new(Mutex::new(0)); let t: Vec<_> = (0..3).map(|i| { let n = n.clone(); std::thread::spawn(move || { *n.lock().unwrap() += i; }) }).collect(); for x in t { x.join().unwrap(); } assert_eq!(*n.lock().unwrap(), 3); }
#[test] fn given(a: u8, s: String) { assert!(a as usize + s.len() < 100000); }
#[test] #[should_panic(expected = "index")] fn panics() { let v = vec![1]; let i = v.len(); assert!(v[i] == 1); }
#[test(simulated)] fn simulated() { let n = Arc::new(Mutex::new(0)); let m = n.clone(); let t = std::thread::spawn(move || { *m.lock().unwrap() += 1; }); *n.lock().unwrap() += 1; t.join().unwrap(); assert_eq!(*n.lock().unwrap(), 2); }
#[test] #[ignore] fn ignored() { assert!(false); }
E
"$clack" test few.cl > few.out 2>&1 || fail "few.cl: $(cat few.out)"
grep -q '^10 passed; 0 failed; 1 ignored' few.out || fail "few.cl: $(tail -1 few.out)"
for one in plain dynamic dropped once shapes pointer threads given panics simulated; do
    CLACK_CACHE_DIR="$W/few-$one" "$clack" test few.cl --verbose -- --exact $one > one.out 2>&1 || fail "$one alone: $(cat one.out)"
    grep -q "^PASS $one " one.out || fail "$one alone did not run: $(cat one.out)"
    [ $one = simulated ] || grep -q '^clack: compiling only what these tests reach' one.out || fail "$one alone: everything was compiled"
    if grep -q 'not all they need' one.out; then fail "$one alone: something it needs was left out: $(cat one.out)"; fi
    if grep -q "using the system's linker: a common symbol" one.out; then fail "$one alone: a common symbol in the runtime"; fi
done
CLACK_CACHE_DIR="$W/few-ignored" "$clack" test few.cl -- --exact ignored --ignored > one.out 2>&1 && fail 'the ignored test passed'
grep -q '^FAIL ignored' one.out || fail "ignored: $(cat one.out)"
# The program with one test in it is not taken for the one with all, nor for that of another test.
export CLACK_CACHE_DIR="$W/few"
"$clack" test few.cl -- --exact plain > /dev/null || fail 'plain'
"$clack" test few.cl -- --exact shapes > one.out 2>&1 && grep -q '^PASS shapes ' one.out || fail 'shapes after plain'
"$clack" test few.cl > one.out 2>&1 || fail "all after some: $(cat one.out)"
grep -q '^10 passed; 0 failed; 1 ignored' one.out && grep -q '^PASS dynamic ' one.out || fail "all after some: $(cat one.out)"
sed 's/Shape::Line(n) => \*n,/Shape::Line(n) => *n + 1,/' few.cl > f2 && mv f2 few.cl
for again in 1 2; do "$clack" test few.cl > one.out 2>&1 && fail 'a wrong edit passed'; grep -q '^FAIL shapes' one.out || fail "after a wrong edit: $(cat one.out)"; done
sed 's/\*n + 1,/*n,/' few.cl > f2 && mv f2 few.cl; "$clack" test few.cl > one.out 2>&1 || fail "after the edit was taken back: $(cat one.out)"
"$clack" test few.cl -o all > /dev/null && ./all --exact dynamic > one.out 2>&1 && grep -q '^PASS dynamic' one.out || fail 'with -o the program has every test'
# A C file of the project calls back into the program: what it can call stays, though no test names it.
mkdir -p withc/src
cat > withc/clack.toml <<'E'
[package]
name = "withc"
version = "0.1.0"
[build]
c_sources = ["src/x.c"]
E
cat > withc/src/x.c <<'E'
#include <stdint.h>
int64_t back(int64_t x);
int64_t there(int64_t x) { return back(x) + 1; }
E
{
    cat <<'E'
#[no_mangle] pub extern "C" fn back(x: i64) -> i64 { helper(x) }
fn helper(x: i64) -> i64 { x * 2 }
extern "C" { #[axiom] #[link_name = "there"] fn there(x: i64) -> i64; }
fn main() {}
#[test] fn far() { assert_eq!(unsafe { there(4) }, 9); }
#[test] fn near() { assert!(1 < 2); }
E
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do echo "struct S$i { a: Vec<String>, b: i64 } fn f$i(s: &S$i) -> i64 { let mut n = s.b; for x in s.a.iter() { n += x.len() as i64 * $i; } n } #[test] fn t$i() { assert_eq!(f$i(&S$i { a: vec![\"ab\".to_string()], b: 1 }), 1 + 2 * $i); }"; done
} > withc/src/main.clack
for one in far near t7; do
    CLACK_CACHE_DIR="$W/withc-$one" "$clack" test withc --verbose -- --exact $one > one.out 2>&1 || fail "$one beside C: $(cat one.out)"
    grep -q "^PASS $one " one.out && grep -q '^clack: compiling only what these tests reach' one.out || fail "$one beside C: $(cat one.out)"
    if grep -q 'not all they need' one.out; then fail "$one beside C: something was left out: $(cat one.out)"; fi
done
echo 'ok   only what is left is compiled'
echo 'test cache ok'
