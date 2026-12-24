#!/usr/bin/env bash
# The syntax of ported Rust: rust_syntax.rs prints the same with and without --release; `cfg`, features and test attributes
# do what they do in Rust; what cannot be right is refused with its reason.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-syntax.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
for how in "" --release; do
  "$clack" run $how "$root/tests/trust/rust_syntax.rs" > "$tmp/out" 2>"$tmp/err" || { echo "FAIL run $how"; cat "$tmp/err"; exit 1; }
  diff "$root/tests/trust/rust_syntax.txt" "$tmp/out" && echo "ok   accepted $how"
done

is() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: expected '$3', got '$2'"; exit 1; }; }
mkdir -p "$tmp/p/src"
printf '[package]\nname = "p"\nversion = "1.2.3"\n\n[features]\ndefault = ["on"]\non = []\nmore = []\n' > "$tmp/p/clack.toml"
cat > "$tmp/p/src/main.cl" <<'CL'
#[cfg(feature = "more")]
fn more() -> i64 { 1 }
#[cfg(not(feature = "more"))]
fn more() -> i64 { 0 }
fn main() {
    println!("{} {} {} {} {}", env!("CARGO_PKG_NAME"), env!("CARGO_PKG_VERSION"), cfg!(feature = "on"), more(), cfg!(debug_assertions));
    println!("{}", cfg!(test));
}
#[cfg(test)]
mod tests {
    #[test] fn passes() { assert!(cfg!(test)); }
    #[test] #[ignore = "slow"] fn left_out() { panic!("must not run") }
    #[test] #[should_panic] fn panics() { panic!("any") }
    #[test] #[should_panic(expected = "the reason")] fn panics_for_the_reason() { panic!("for the reason") }
}
CL
is "default feature and version" "$("$clack" run "$tmp/p" | tr '\n' ' ')" "p 1.2.3 true 0 true false "
is "--features" "$("$clack" run "$tmp/p" --features more | head -1)" "p 1.2.3 true 1 true"
is "without --features again" "$("$clack" run "$tmp/p" | head -1)" "p 1.2.3 true 0 true"
is "--release" "$("$clack" run "$tmp/p" --release | head -1)" "p 1.2.3 true 0 false"
is "test attributes" "$("$clack" test "$tmp/p" | sed 's/ (.*//' | tr '\n' ';')" "PASS passes;IGNORED left_out;PASS panics;PASS panics_for_the_reason;3 passed; 0 failed; 1 ignored;"
printf '#[test] #[should_panic(expected = "this")] fn t() { panic!("that") }\n#[test] #[should_panic] fn u() {}\nfn main() {}\n' > "$tmp/s.cl"
is "should_panic that does not" "$("$clack" test "$tmp/s.cl" 2>/dev/null | tail -1 || true)" "0 passed; 2 failed"

# What is read from outside the sources is read again at every build.
printf 'fn main() { println!("{} {}", include_str!("in.txt"), env!("CLACK_T")); }\n' > "$tmp/i.cl"
echo -n one > "$tmp/in.txt"; is "include_str! and env!" "$(CLACK_T=a "$clack" run "$tmp/i.cl")" "one a"
echo -n two > "$tmp/in.txt"; is "changed file and variable" "$(CLACK_T=b "$clack" run "$tmp/i.cl")" "two b"

refuses() {  # what, code, words of the message, program
  printf '%s\n' "$4" > "$tmp/r.rs"
  if "$clack" build "$tmp/r.rs" -o "$tmp/r.bin" > "$tmp/log" 2>&1; then echo "FAIL accepted: $1"; exit 1; fi
  { grep -q "error\[$2\]" "$tmp/log" && grep -qF "$3" "$tmp/log"; } && echo "ok   refuses $1" || { echo "FAIL $1"; cat "$tmp/log"; exit 1; }
}
refuses "a call no rule matches" CL2002 "no rule of this macro matches" 'macro_rules! a { (x) => { 1 }; } fn main() { a!(y); }'
refuses "a macro that calls itself" CL2001 "calls itself without end" 'macro_rules! a { () => { a!() }; } fn main() { a!(); }'
refuses "a repeated fragment used once" CL2002 "outside a repetition" 'macro_rules! a { ($($x:ident)*) => { $x }; } fn main() { a!(p q); }'
refuses "unequal repetitions" CL2002 "different numbers of times" 'macro_rules! a { ($($x:ident)* ; $($y:ident)*) => {{ $( let $x = $y; )* }}; } fn main() { a!(p q ; r); }'
refuses "a macro the block no longer has" CL6001 "unsupported macro" 'fn f() { macro_rules! a { () => { 1 }; } } fn main() { a!(); }'
refuses "the caller's name from inside a macro" CL3005 "undefined variable" 'macro_rules! a { () => { let z = 1; }; } fn main() { a!(); let y = z; }'
refuses "an unknown item macro" CL2002 "no macro_rules! of this name" 'nothing! { x } fn main() {}'
refuses "thread_local!" CL2002 "thread_local! is not supported" 'thread_local! { static X: i64 = 0; } fn main() {}'
refuses "compile_error!" CL2002 "only on another system" '#[cfg(unix)] compile_error!("only on another system"); #[cfg(windows)] compile_error!("only on another system"); fn main() {}'
refuses "a letter beyond ASCII in a byte string" CL1001 "a byte string has ASCII" 'fn main() { let a = b"é"; }'
refuses "a variable that is not set" CL2002 "is not set" 'fn main() { env!("CLACK_NOT_SET_ANYWHERE"); }'
refuses "concat! of what is not a literal" CL2002 "literals only" 'fn main() { let x = concat!(1 + 2); }'
refuses "a name that only a test has" CL3005 "undefined variable" 'fn main() { #[cfg(test)] let t = 1; let u = t; }'
refuses "a syntax error that is left out" CL2001 "expected" 'fn main() { #[cfg(windows)] let = ; }'
