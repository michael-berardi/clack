#!/usr/bin/env bash
# `#[requires(e)]` and `#[ensures(e)]` are contracts like `requires { e }` and `ensures { e }`. 0.5.1 read them and then checked nothing.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-contracts.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
says() {  # command, text that must be in the output ('' for none), exit code 0 or 1, what; the program on stdin
  cat > "$tmp/p.cl"
  local rc=0; "$clack" $1 "$tmp/p.cl" > "$tmp/log" 2>&1 || rc=1
  if [ $rc = "$3" ] && grep -qF -- "$2" "$tmp/log"; then echo "ok   $4"
  else echo "FAIL $4: exit $rc, $(head -c 300 "$tmp/log")"; bad=1; fi
}
main='fn main() { println!("{}", f(-4)); }'
for dialect in '' '#![dialect(Rust)]'; do
  says "verify --strict" "error[CL5010]: unproved ensures obligation in f" 1 "a wrong ensures is not proved $dialect" <<< "$dialect
#[ensures(result >= 0)]
fn f(k: i64) -> i64 { k }
$main"
  says run "panic: ensures failed" 1 "and stops the program $dialect" <<< "$dialect
#[ensures(result >= 0)]
fn f(k: i64) -> i64 { k }
$main"
  says "verify --strict" "error[CL5010]: unproved requires obligation in main" 1 "a call that breaks a requires is not proved $dialect" <<< "$dialect
#[requires(k > 0)]
fn f(k: i64) -> i64 { k }
$main"
  says run "panic: requires failed" 1 "and stops the program $dialect" <<< "$dialect
#[requires(k > 0)]
fn f(k: i64) -> i64 { k }
$main"
done
says "verify --strict" "contract-verified: " 0 "a right one is proved" <<< "#[ensures(result == k)]
fn f(k: i64) -> i64 { k }
$main"
says run "panic: ensures failed" 1 "on a method, after another attribute" <<'E'
struct T { v: i64 }
impl T {
    #[pure]
    #[ensures(result > self.v)]
    pub fn f(&self) -> i64 { self.v }
}
fn main() { let t = T { v: 1 }; println!("{}", t.f()); }
E
for own in 'mod files { pub fn old(age: i64) -> i64 { age - 30 } }' 'fn old(age: i64) -> i64 { age - 30 }' 'struct T { v: i64 } impl T { fn old(&self, k: i64) -> i64 { k - 30 } }'; do
  says run "2" 0 "old(..) in a contract is the value before, beside: $own" <<< "$own
fn put(a: &mut i64) ensures { *a == old(*a) + 1 } { *a = *a + 1; }
fn main() { let mut a = 1; put(&mut a); println!(\"{}\", a); }"
  says run "panic: ensures failed" 1 "and a wrong one stops the program" <<< "$own
#[ensures(*a == old(*a) - 30)]
fn put(a: &mut i64) { *a = *a + 1; }
fn main() { let mut a = 1; put(&mut a); println!(\"{}\", a); }"
done
says "verify --strict" "unproved requires obligation in main" 1 "on an extern function, where the program is verified" <<'E'
extern "C" { #[axiom] #[requires(k > 0)] fn abs(k: i32) -> i32; }
fn main() { println!("{}", unsafe { abs(0) }); }
E
wrong="a contract attribute belongs on a function"
says check "$wrong" 1 "not on a struct" <<< '#[ensures(result >= 0)]
struct S { a: i64 }
fn main() {}'
says check "$wrong" 1 "not on a field" <<< 'struct S { #[requires(a > 0)] a: i64 }
fn main() {}'
says check "$wrong" 1 "not on an extern block" <<< '#[ensures(result >= 0)]
extern "C" { #[axiom] fn abs(k: i32) -> i32; }
fn main() {}'
says check "belongs to a loop" 1 "an invariant is not one of a function" <<< "#[invariant(k > 0)]
fn f(k: i64) -> i64 { k }
$main"
says check "error[CL2001]" 1 "one that says nothing" <<< "#[ensures]
fn f(k: i64) -> i64 { k }
$main"
says check "error[" 1 "one that is not a condition" <<< "#[ensures(result + 1)]
fn f(k: i64) -> i64 { k }
$main"
printf '#[ensures(result == k)]\nfn f(k: i64) -> i64 {\n    k\n}\n' > "$tmp/fmt.cl"; cp "$tmp/fmt.cl" "$tmp/kept"
"$clack" fmt "$tmp/fmt.cl" > /dev/null
if cmp -s "$tmp/fmt.cl" "$tmp/kept"; then echo "ok   the formatter leaves it as it is"; else echo "FAIL the formatter: $(cat "$tmp/fmt.cl")"; bad=1; fi
exit $bad
