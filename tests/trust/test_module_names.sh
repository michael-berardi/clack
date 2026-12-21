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
exit "$bad"
