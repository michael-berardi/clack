#!/usr/bin/env bash
# What is often written by mistake: one message that says what is meant, and where only one thing can be, a fix that `check --fix` applies.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
work=$(mktemp -d "${TMPDIR:-/tmp}/clack-mistakes.XXXXXX"); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache" NO_COLOR=1
cd "$work"
fail() { echo "FAIL $*"; cat err; exit 1; }
# how many errors, what is said; the program comes from stdin
wrong() {
    local n=$1; shift; cat > m.cl
    if "$clack" check m.cl > err 2>&1; then fail "accepted: $(cat m.cl)"; fi
    [ "$(grep -c '^error' err)" = "$n" ] || fail "not $n errors: $(cat m.cl)"
    for said in "$@"; do grep -qF -- "$said" err || fail "not said: $said"; done
    if grep -q 'cannot lower' err; then fail 'an inner word of the compiler'; fi
}
fixed() {  # the same, and what the program is after `check --fix`
    printf '%s\n' "$1" > m.cl
    "$clack" check --fix m.cl > err 2>&1 || true
    [ "$(cat m.cl)" = "$2" ] || { cat m.cl; fail "not fixed: $1"; }
    "$clack" check m.cl > err 2>&1 || fail "still wrong: $2"
}
quiet() { cat > m.cl; "$clack" check m.cl > err 2>&1 || fail "refused: $(cat m.cl)"; if grep -q '^warning' err; then fail "a warning: $(cat m.cl)"; fi; }

# Names the library does not have.
wrong 1 "'std::regex::Regex::new' is not in Clack's library" 'std::regex::is_match' 'std::regex::replace_all' <<< 'fn main() { let r = std::regex::Regex::new("a"); println!("{}", r.is_match("a")); }'
wrong 1 "'regex::Regex::new' is not in Clack's library" 'std::regex::is_match' <<< 'fn main() { let r = regex::Regex::new("a").unwrap(); }'
wrong 1 "'std::io::read_all_stdin' is not in Clack's library" 'std::io::read_stdin()' <<< 'fn main() { let s = std::io::read_all_stdin(); }'
wrong 1 'expected 1, got 0' 'std::io::read_stdin()' <<< 'fn main() { let s = std::io::read_to_string(); }'
wrong 1 "'std::time::yesterday' is not in Clack's library" '`std::time` has `unix_secs`, `unix_ms`, `monotonic_ns`, `sleep_ms`.' <<< 'fn main() { let t = std::time::yesterday(); }'
wrong 1 'Did you mean `fs::write`?' <<< 'fn main() { std::fs::write_file("a", "b"); }'

# Invalid variants poison their bindings, including field and method chains, not the other arms.
wrong 2 "invalid variant pattern 'Ok' for ClackHttpResponse" "invalid variant pattern 'Err' for ClackHttpResponse" 'Use `.status`, `.body` and `.error` directly' <<< 'fn f() { match std::http::get("") { Ok(r) => println!("{} {}", r.status, r.body.len()), Err(e) => println!("{}", e) } } fn main() {}'
quiet <<< 'fn f() { let r = std::http::get(""); println!("{} {} {}", r.status, r.body.len(), r.error); } fn main() {}'

wrong 2 "invalid variant pattern 'Bogus' for i64" '`i64` has no method `bad_method`' <<< 'fn main() { match 3 { Bogus(x) => println!("{}", x.body.len()), _ => { let a = 1i64; println!("{}", a.bad_method()); } } }'
wrong 1 'expected 1, got 0' <<< 'fn main() { std::http::sse_headers(); }'

# Lists that `flatten` cannot take apart; those that it can.
wrong 1 'error[CL3003]: `flatten` has nothing to take apart in a `Vec<String>`' "Clack's built-in std::fs::read_dir" <<< 'fn main() { for e in std::fs::read_dir(".").unwrap().flatten() { println!("{}", e); } }'
wrong 1 'error[CL3003]: `flatten`' <<< 'fn main() { let d = std::fs::read_dir(".").unwrap(); for e in d.flatten() { println!("{}", e); } }'
quiet <<< 'fn main() { let v = vec![vec![1], vec![2]]; for e in v.iter().flatten() { println!("{}", e); } let o: Option<Option<i64>> = Some(None); println!("{:?}", o.flatten()); }'

# Quotes.
wrong 1 'unexpected character' 'clack -e -' <<< 'fn main() { let s = \x27a b\x27 @ $; }'
wrong 1 'expected `)`' 'in line 1, ended at its first `"#`' 'write `r##".."##`' <<< 'fn main() { println!("{}", r#"<a href="#top">x</a>"#); }'
printf 'fn main() {\n    let s = r#"a "b"# c"#;\n    println!("{}", s);\n}\n' | wrong 1 'in line 2, ended at its first `"#`'
for f in 'f(r#"a"# 1)' 'f(r#"a"# x)' 'f(r#"a"# "b")' 'f(r#"a"# 1, r#"b"#)'; do  # only a comma is missing
    wrong 1 'expected `)`' <<< "fn f(a: &str, b: i64) {} fn main() { let x = 1; $f; }"
    if grep -q 'raw string' err; then fail "a raw string that ended where it should: $f"; fi
done
wrong 2 <<< $'fn main() { @ @ @ }\nfn f() { @ @ }'
quiet <<< 'fn main() { println!("{}{}", r##"<a href="#top">"##, r#"x"#); }'

# What only one thing can be meant by.
fixed $'fn main() {\n    println("hi");\n    eprint("x");\n    assert(1 < 2);\n    if false { panic("no {}", 1); }\n}' $'fn main() {\n    println!("hi");\n    eprint!("x");\n    assert!(1 < 2);\n    if false { panic!("no {}", 1); }\n}'
wrong 1 'Did you mean `println!(...)`?' '`println!("{}", value)`' <<< 'fn main() { let x = 5; println(x); }'
fixed $'fn main() {\n    let s = "a".to_string();\n    s = s.replace("a", "b");\n    s = s.replace("b", "c");\n    let v = vec![1];\n    let w = &mut v;\n    w.push(2);\n    println!("{} {}", s, v.len());\n}' $'fn main() {\n    let mut s = "a".to_string();\n    s = s.replace("a", "b");\n    s = s.replace("b", "c");\n    let mut v = vec![1];\n    let w = &mut v;\n    w.push(2);\n    println!("{} {}", s, v.len());\n}'
wrong 1 'error[CL3008]' 'The `let` in line 2, column 9 makes `n` without `mut`.' 'write `let mut` there: `mut n`' <<< $'fn main() {\n    let n = 1;\n    n += 1;\n    println!("{}", n);\n}'
wrong 1 'error[CL3008]' 'Use let mut or a mutable reference.' <<< 'fn f(n: i64) -> i64 { n += 1; n } fn main() { println!("{}", f(1)); }'
fixed $'import std::fs;\nfn main() { println!("{}", fs::exists("m.cl")); }' $'use std::fs;\nfn main() { println!("{}", fs::exists("m.cl")); }'
wrong 1 'this is `use` here, not `import`' <<< 'fn main() { import std::fs; }'
wrong 1 'error[CL3003]' 'let v: serde_json::Value = serde_json::from_str(..)?;' <<< 'fn main() { let v = serde_json::from_str("{}").unwrap(); println!("{}", v); }'
wrong 1 "no method 'display'" 'is a `String` in Clack already' <<< 'fn main() { println!("{}", std::env::current_dir().unwrap().display()); }'

# A function that only calls itself; and what is none.
for f in 'fn r() -> u32 { r() }' 'fn r(n: u32) -> u32 { return r(n - 1); }' 'fn r(n: u32) { r(n); }' 'fn r<T: Copy>(t: T) -> T { r(t) } fn k() { r(1); r("a"); }'; do
    echo "$f fn main() { println!(\"m\"); }" > m.cl
    "$clack" check m.cl > err 2>&1 || fail "refused: $f"
    [ "$(grep -c '^warning\[CL3015\]' err)" = 1 ] || fail "no warning: $f"
    [ "$("$clack" run m.cl 2> /dev/null)" = m ] || fail "does not run: $f"
done
for f in 'fn r(n: u32) -> u32 { if n == 0 { 0 } else { r(n - 1) } }' 'fn r(n: Option<u32>) -> Option<u32> { r(Some(n?)) }' 'struct S; impl S { fn r(&self) -> u32 { r() } } fn r() -> u32 { 1 }' \
    'fn r(r: fn(i64) -> i64) -> i64 { r(1) }' 'mod a { pub fn r() -> u32 { 2 } } fn r() -> u32 { a::r() }' 'fn r(n: u32) -> u32 { r(q(n)) } fn q(n: u32) -> u32 { std::process::exit(0) }' \
    'fn a(n: u32) -> u32 { b(n) } fn b(n: u32) -> u32 { if n > 1 { a(n - 1) } else { n } }'; do
    quiet <<< "$f fn main() { println!(\"m\"); }"
done
echo 'ok   what is often written by mistake'
