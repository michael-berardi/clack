#!/usr/bin/env bash
# A call names one function: std:: is never shadowed by a user function, modules may reuse a name, and an
# unqualified name that fits several modules is refused, not guessed. Also: &mut reborrows and regex counts.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-names.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
bad=0
expect() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: expected [$3], got [$2]"; bad=1; fi; }
manifest() { mkdir -p "$1/src"; printf '[package]\nname = "names"\nversion = "0.1.0"\nedition = "2026"\nentry = "src/main.cl"\n' > "$1/clack.toml"; }

p="$tmp/modules"; manifest "$p"
cat > "$p/src/alpha.cl" <<'CL'
pub fn who() -> String { "alpha" }
pub fn parse(argv: Vec<String>) -> usize { argv.len() }
pub fn inner() -> String { who() }
pub fn work(n: i64) -> i64 { n + 1 }
CL
cat > "$p/src/beta.cl" <<'CL'
pub fn who() -> String { "beta" }
pub fn inner2() -> String { who() }
pub fn work(n: i64) -> i64 { n + 100 }
CL
cat > "$p/src/process.cl" <<'CL'
pub fn exit(code: i64) -> i64 { code * 2 }
CL
cat > "$p/src/main.cl" <<'CL'
mod alpha;
mod beta;
mod process;
fn who() -> String { "root" }
fn main() {
    let j = std::json::parse("{\"n\":3}");
    let t = std::thread::spawn(beta::work, 5);
    println!("{} {} {} {} {} {} {} {} {}", who(), alpha::who(), beta::who(), alpha::inner(), beta::inner2(), j.is_ok(), alpha::parse(Vec::new()), std::thread::join(t), process::exit(21));
}
CL
expect "same names in different modules" "$("$clack" run "$p" 2>&1 | tail -1)" "root alpha beta alpha beta true 0 105 42"

p="$tmp/ambiguous"; manifest "$p"
printf 'pub fn who() -> i64 { 1 }\n' > "$p/src/alpha.cl"; printf 'pub fn who() -> i64 { 2 }\n' > "$p/src/beta.cl"
printf 'mod alpha;\nmod beta;\nfn main() { println!("{}", who()); }\n' > "$p/src/main.cl"
expect "ambiguous unqualified call is refused" "$("$clack" check "$p" 2>&1 | grep -c 'CL3002.*ambiguous' | sed 's/^[1-9][0-9]*$/yes/')" yes

p="$tmp/contract"; manifest "$p"
printf '#[total]\npub fn half(n: i64) -> i64 requires { n >= 10 } { n / 2 }\n' > "$p/src/alpha.cl"
printf '#[total]\npub fn half(n: i64) -> i64 requires { n >= 0 } { n / 2 }\n' > "$p/src/beta.cl"
printf 'mod alpha;\nmod beta;\nfn main() { println!("{}", beta::half(4)); }\n' > "$p/src/main.cl"
expect "contract of the named function is proved" "$("$clack" verify --strict "$p" >/dev/null 2>&1 && echo proved || echo refused)" proved
printf 'mod alpha;\nmod beta;\nfn main() { println!("{}", alpha::half(4)); }\n' > "$p/src/main.cl"
expect "contract of the other function still binds" "$("$clack" verify --strict "$p" >/dev/null 2>&1 && echo proved || echo refused)" refused

one() { printf '%s\n' "$2" > "$tmp/one.cl"; expect "$1" "$("$clack" run "$tmp/one.cl" 2>&1 | tail -1)" "$3"; }
one "nested modules that end alike" 'mod a { pub mod sub { pub fn who() -> String { "a" } pub fn in_a() -> String { who() } } } mod b { pub mod sub { pub fn who() -> String { "b" } pub fn in_b() -> String { who() } } }
fn main() { println!("{} {} {} {}", a::sub::who(), b::sub::who(), a::sub::in_a(), b::sub::in_b()); }' "a b a b"
one "crate, super and self" 'fn who() -> String { "root" } mod a { pub fn who() -> String { "a" } pub fn all() -> String { format!("{} {} {}", crate::who(), super::who(), self::who()) } }
fn main() { println!("{}", a::all()); }' "root root a"
one "use of a module, of one name and of everything" 'mod a { pub mod util { pub fn f() -> i64 { 1 } pub const K: i64 = 10; } pub mod deep { use super::util; pub fn g() -> i64 { util::f() + util::K } } }
mod b { pub mod util { pub fn f() -> i64 { 2 } pub const K: i64 = 20; } pub mod deep { use crate::b::util::*; pub fn g() -> i64 { f() + K } } } mod c { use crate::b::util::f; pub fn g() -> i64 { f() } }
fn main() { println!("{} {} {}", a::deep::g(), b::deep::g(), c::g()); }' "11 22 2"
one "constants belong to their module" 'mod a { fn v() -> i64 { 1 } pub const X: i64 = v(); pub fn x() -> i64 { X } } mod b { fn v() -> i64 { 2 } pub const X: i64 = v(); pub fn x() -> i64 { X } }
fn main() { println!("{} {} {} {}", a::X, b::X, a::x(), b::x()); }' "1 2 1 2"
one "a local never stands in for a name inside a constant" 'const BASE: i64 = 1; const NEXT: i64 = BASE + 1;
fn main() { let BASE = 50; println!("{} {}", BASE, NEXT); }' "50 2"
one "an extern function and a module function" 'extern "C" { #[axiom] fn abs(x: i32) -> i32; } mod a { pub fn abs(x: i64) -> i64 { let y = unsafe { crate::abs(-7) }; (y as i64) + x } }
fn main() { println!("{} {}", unsafe { abs(-5) }, a::abs(100)); }' "5 107"
one "a #[no_mangle] function and a root one" 'fn who() -> String { "root" } mod a { #[no_mangle] pub fn who() -> String { "a" } }
fn main() { println!("{} {}", who(), a::who()); }' "root a"
one "a pure module named like a library one" 'mod fs { #[pure] pub fn next(x: i64) -> i64 { x + 1 } } #[pure] fn f() -> i64 { fs::next(5) }
fn main() { println!("{}", f()); }' 6
refuse() { printf '%s\n' "$2" > "$tmp/one.cl"; expect "$1" "$("$clack" check "$tmp/one.cl" 2>&1 | grep -c "$3" | sed 's/^[1-9][0-9]*$/yes/')" yes; }
refuse "a path to the wrong module" 'mod a { pub fn f() -> i64 { 1 } } fn main() { println!("{}", crate::f()); }' CL3009
refuse "a shortened path that fits two modules" 'mod a { pub mod u { pub fn f() -> i64 { 1 } } } mod b { pub mod u { pub fn f() -> i64 { 2 } } } fn main() { println!("{}", u::f()); }' CL3002
refuse "one type name in two modules" 'mod a { pub struct S { x: i64 } } mod b { pub struct S { y: i64 } } fn main() {}' CL3002
printf 'mod a { pub mod s { #[total] pub fn half(n: i64) -> i64 requires { n >= 0 } { n / 2 } } }\nmod b { pub mod s { #[total] pub fn half(n: i64) -> i64 requires { n >= 100 } { n / 2 } } }\nfn main() { println!("{}", b::s::half(4)); }\n' > "$tmp/one.cl"
expect "contract of a nested module's function binds" "$("$clack" verify --strict "$tmp/one.cl" >/dev/null 2>&1 && echo proved || echo refused)" refused

cat > "$tmp/reborrow.cl" <<'CL'
struct L { n: i64 }
fn add(l: &mut L) -> bool { l.n = l.n + 1; l.n > 1 }
fn twice(l: &mut L) -> i64 { if !add(l) { add(l); } add(l); l.n }
fn main() { let mut l = L { n: 0 }; println!("{} {}", twice(&mut l), l.n); }
CL
expect "a &mut parameter is reborrowed, not consumed" "$("$clack" run "$tmp/reborrow.cl" 2>&1 | tail -1)" "3 3"
cat > "$tmp/moved.cl" <<'CL'
struct B { s: String }
fn eat(b: B) -> usize { b.s.len() }
fn main() { let b = B { s: "x" }; println!("{} {}", eat(b), eat(b)); }
CL
expect "an owned value is still consumed" "$("$clack" check "$tmp/moved.cl" 2>&1 | grep -c CL4003 | sed 's/^[1-9][0-9]*$/yes/')" yes
cat > "$tmp/alias.cl" <<'CL'
struct L { n: i64 }
fn both(a: &mut L, b: &mut L) { a.n = 1; b.n = 2; }
fn f(l: &mut L) { both(l, l); }
fn main() { let mut l = L { n: 0 }; f(&mut l); }
CL
expect "one &mut is never lent twice at once" "$("$clack" check "$tmp/alias.cl" >/dev/null 2>&1 && echo accepted || echo refused)" refused

lend() {
  printf 'struct L { n: i64 }\nfn both(a: &mut L, b: &mut L) { a.n = 1; b.n = 2; }\nfn mixed(a: &mut L, b: &L) -> i64 { a.n = 1; b.n }\n%s\nfn main() { let mut l = L { n: 0 }; f(&mut l); }\n' "$2" > "$tmp/lend.cl"
  expect "$1" "$("$clack" check "$tmp/lend.cl" 2>&1 | grep -c CL4004 | sed 's/^[1-9][0-9]*$/refused/; s/^0$/accepted/')" "$3"
}
lend "explicit double reborrow" 'fn f(l: &mut L) { both(&mut *l, &mut *l); }' refused
lend "mutable and shared reborrow together" 'fn f(l: &mut L) -> i64 { mixed(&mut *l, &*l) }' refused
lend "use while a reborrow is held" 'fn f(l: &mut L) { let r = &mut *l; l.n = 5; r.n = 6; }' refused
lend "use after a reborrow has ended" 'fn f(l: &mut L) { let r = &mut *l; r.n = 6; l.n = 5; }' accepted
lend "a reborrow may be returned" 'fn g(l: &mut L) -> &mut L { &mut *l } fn f(l: &mut L) { let r = g(l); r.n = 3; }' accepted
lend "one call after another" 'fn f(l: &mut L) { mixed(l, &L { n: 1 }); mixed(l, &L { n: 2 }); }' accepted

cat > "$tmp/regex.cl" <<'CL'
fn m(p: String, t: String) -> String { if std::regex::is_match(p, t) { "1" } else { "0" } }
fn main() {
    print!("{}{}{}{}", m("^[0-9]{3}$", "123"), m("^[0-9]{3}$", "12"), m("^[0-9]{3}$", "1234"), m("^(ab){2}$", "abab"));
    print!("{}{}{}{}", m("^a{2,}$", "a"), m("^a{2,}$", "aaaa"), m("^a{1,2}b$", "aab"), m("^a{1,2}b$", "aaab"));
    print!("{}{}{}{}", m("^a{0}b$", "b"), m("^x{,2}$", "x{,2}"), m("^{\"k\"}$", "{\"k\"}"), m("^(a|b){2}c$", "bac"));
    println!("{}{}", m("^(a{2}){2}$", "aaaa"), m("^a{3,2}$", "aaa"));
}
CL
expect "regex repeat counts" "$("$clack" run "$tmp/regex.cl" 2>&1 | tail -1)" "10010110111110"
cat > "$tmp/ranges.cl" <<'CL'
fn main() {
    let mut class = "[".to_string();
    for i in 0..2000 { class.push_str("\\w"); }
    class.push_str("]");
    println!("{}", std::regex::is_match(format!("({}{{100}}){{99}}", class), "a"));
}
CL
"$clack" build -o "$tmp/ranges" "$tmp/ranges.cl" >/dev/null 2>&1
expect "a repeated class cannot exhaust memory" "$( (ulimit -v 1000000 2>/dev/null || true; "$tmp/ranges") 2>&1 | tail -1)" false

cat > "$tmp/uses.cl" <<'CL'
mod a {
    pub fn f() -> i64 { 1 }
    pub fn g() -> i64 { 2 }
    pub const K: i64 = 5;
    pub mod deep { pub fn f() -> i64 { 3 } pub fn k() -> i64 { 4 } }
}
mod b { pub fn f() -> i64 { 99 } pub fn g() -> i64 { 98 } pub fn k() -> i64 { 97 } pub const K: i64 = 96; }
use a::{f, g as gg, deep::{self, k}, K as LIMIT,};
use b::*;
fn main() { println!("{} {} {} {} {} {}", f(), gg(), g(), deep::f(), k(), LIMIT); }
CL
expect "groups, aliases and a named use before a *" "$("$clack" run "$tmp/uses.cl" 2>&1 | tail -1)" "1 2 98 3 4 5"
one "a re-exported name, from outside and from the crate root" 'mod a { pub fn f() -> i64 { 42 } pub const K: i64 = 7; } mod b { pub use crate::a::{f, K}; use crate::a; pub fn g() -> i64 { self::f() + a::f() } } mod c { pub fn f() -> i64 { 1 } pub fn h() -> i64 { super::f() } }
use a::f; fn main() { println!("{} {} {} {} {}", b::f(), b::K, b::g(), c::h(), crate::f()); }' "42 7 84 42 42"
one "a module under another name" 'mod a { pub fn f() -> i64 { 42 } } mod c { pub fn f() -> i64 { 7 } } use a as b; use b::f;
fn main() { println!("{} {}", f(), crate::b::f()); }' "42 42"
one "uses that lead back to themselves" 'mod a { pub mod a { pub use super::super::b::*; pub fn f() -> i64 { 1 } } } mod b { pub use super::a::a::*; pub fn g() -> i64 { 2 } } use a::a; use b::*;
fn main() { println!("{} {} {}", a::f(), g(), a::g()); }' "1 2 2"
one "a C function under another name" 'mod a { #[axiom] extern "C" { fn abs(x: i32) -> i32; } } mod b { pub fn absolute(x: i64) -> i64 { x + 100 } } use a::abs as absolute;
fn main() { println!("{}", unsafe { absolute(-7) }); }' 7
one "a library function, under its name and another" 'mod a { pub fn parse(x: String) -> bool { false } } use std::json::parse; use std::json::parse as read;
fn main() { println!("{} {}", parse("{}").is_ok(), read("{}").is_ok()); }' "true true"
one "a local never stands in for a constant" 'mod a { pub const N: i64 = 42; } mod b { pub const N: i64 = 43; } mod c { pub const L: i64 = 5; } use c::L as M;
fn main() { let L: i64 = 9; let a__N: i64 = 1; let b__N: i64 = 2; println!("{} {} {}", M, a::N, b::N); }' "5 42 43"
one "methods of one name on two types" 'struct A { n: i64 } struct B { n: i64 } impl A { fn add(&mut self, n: i64) { self.n += n; } } impl B { fn add(&mut self, s: String) { self.n += s.len() as i64; } }
fn main() { let mut a = A { n: 1 }; let mut b = B { n: 2 }; a.add(1); b.add("hi"); println!("{} {}", a.n, b.n); }' "2 4"
refuse "a constant of another module by a path to the root" 'mod a { pub const N: i64 = 1; } fn main() { println!("{}", crate::N); }' CL3005
refuse "a C function of another module by a path to the root" 'mod a { #[axiom] extern "C" { fn abs(x: i32) -> i32; } } fn main() { println!("{}", unsafe { crate::abs(-7) }); }' CL3009
refuse "an imported library call in a pure function" 'use std::fs::remove_file; #[pure] fn f() -> i64 { remove_file("/none"); 1 } fn main() {}' CL31
unclear() {
  printf 'mod a { pub fn f() -> i64 { 1 } pub const K: i64 = 1; }\nmod b { pub fn f() -> i64 { 2 } pub const K: i64 = 2; }\n%s\n' "$2" > "$tmp/unclear.cl"
  expect "$1" "$("$clack" check "$tmp/unclear.cl" 2>&1 | grep -c CL3002 | sed 's/^[1-9][0-9]*$/ambiguous/')" ambiguous
}
unclear "one name from two *" 'use a::*; use b::*; fn main() { println!("{}", f()); }'
unclear "one name used from two modules" 'use a::f; use b::f; fn main() { println!("{}", f()); }'
unclear "one constant from two *" 'use a::*; use b::*; fn main() { println!("{}", K); }'
cat > "$tmp/extern.cl" <<'CL'
mod a { #[axiom] extern "C" { fn abs(x: i32) -> i32; } pub fn c() -> i32 { unsafe { abs(-3) } } }
mod b { pub fn abs(x: i64) -> i64 { x + 100 } }
use b::abs;
fn main() { println!("{} {}", abs(5), a::c()); }
CL
expect "a used function before a C one elsewhere" "$("$clack" run "$tmp/extern.cl" 2>&1 | tail -1)" "105 3"
cat > "$tmp/shadow.cl" <<'CL'
const X: i64 = 10;
mod a {
    pub const X: i64 = 20;
    pub fn f() -> i64 { let X: i64 = 99; X + crate::X + self::X }
    pub fn g(x: i64) -> i64 requires { x < crate::X } { let X: i64 = 0; x + X }
}
fn main() { let X: i64 = 1; println!("{} {} {} {} {}", X, crate::X, a::X, a::f(), a::g(9)); }
CL
expect "a path names the item, whatever locals there are" "$("$clack" run "$tmp/shadow.cl" 2>&1 | tail -1)" "1 10 20 129 9"
printf 'mod a { pub const C: i64 = 1; }\nfn main() { let mut C: i64 = 5; C = 6; a::C = 2; println!("{}", C); }\n' > "$tmp/constant.cl"
expect "a constant is not written through a local's name" "$("$clack" check "$tmp/constant.cl" 2>&1 | grep -c CL3008 | sed 's/^[1-9][0-9]*$/refused/')" refused
cat > "$tmp/new.cl" <<'CL'
struct H { n: i64 }
impl H { fn new(n: i64) -> Self { Self { n: n } } fn from(n: i64) -> H { let h = Self::new(n); H { n: h.n + 1 } } fn insert(&mut self, a: i64) { self.n = a; } }
struct K { n: i64 }
impl K { fn new() -> K { K { n: 9 } } }
fn main() {
    let mut v: Vec<i64> = Vec::new(); v.push(1);
    let mut m: Map<String, i64> = Map::new(); m.insert(String::from("a"), 4);
    let mut h = H::from(2); h.insert(h.n + 1);
    println!("{} {} {} {} {}", v.len(), m.get("a").unwrap(), String::new().len(), h.n, K::new().n);
}
CL
expect "a new, a from and an insert of one's own beside the library's" "$("$clack" run "$tmp/new.cl" 2>&1 | tail -1)" "1 4 0 4 9"
refuse "a parameter of a type left open" 'fn f(v: &_) -> i64 { *v } fn main() { let v: Vec<i32> = vec![1, 2]; println!("{}", f(&v[0])); }' CL3003
refuse "a result of a type left open" 'fn f() -> Vec<_> { vec![1] } fn main() { println!("{}", f().len()); }' CL3003
expect "a function with type parameters" "$(printf '%s\n' 'fn id<T>(v: T) -> T { v } fn main() { println!("{}", id(1)); }' > "$tmp/typed.cl"; "$clack" run "$tmp/typed.cl" 2>&1)" "1"
expect "a method with type parameters" "$(printf '%s\n' 'struct P { v: i64 } impl P { fn a<T>(&self, x: T) -> i64 { self.v } } fn main() { println!("{}", P { v: 3 }.v); }' > "$tmp/typed.cl"; "$clack" run "$tmp/typed.cl" 2>&1)" "3"
expect "a type with type parameters" "$(printf '%s\n' 'struct P<T> { v: T } fn main() { let p = P { v: 3 }; println!("{}", p.v); }' > "$tmp/typed.cl"; "$clack" run "$tmp/typed.cl" 2>&1)" "3"
one "a type's functions and variants by another name" 'struct P { x: i64 } impl P { fn new(x: i64) -> P { P { x: x } } } type A = P; type B = A; enum E { One(i64), Two } type F = E; mod m { pub struct Q { pub n: i64 } impl Q { pub fn new(n: i64) -> Q { Q { n: n } } } pub type R = Q; } fn main() { let a = A::new(3); let b = B::new(4); let r = m::R::new(5); let e = F::One(6); match e { F::One(n) => println!("{} {} {} {}", a.x, b.x, r.n, n), F::Two => {} } }' '3 4 5 6'
exit "$bad"
