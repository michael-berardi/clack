#!/usr/bin/env bash
# A test program takes the arguments of Rust's test programs; a test may start its own program again for one other test.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-$root/build/clack}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-testargs.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
mkdir "$tmp/src"
cat > "$tmp/src/one.cl" <<'CL'
pub fn f() -> i64 { 1 }
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn alpha() { assert_eq!(f(), 1); }
    #[test]
    fn beta() { assert_eq!(f(), 1); }
}
CL
cat > "$tmp/src/main.cl" <<'CL'
mod one;
fn main() { println!("{}", one::f()); }
#[test]
fn top() {}
mod inner { pub mod deep { #[test] fn beta() {} #[test] fn gamma() {} } }
#[test] #[ignore] fn slow() { println!("slow ran"); }
#[test] fn ends() { if std::env::var_os("ENDS").is_some() { std::process::exit(87); } }
#[test] fn starts() {
    let o = std::process::Command::new(std::env::current_exe().unwrap()).args(["--exact", "ends", "--nocapture"]).env("ENDS", "1").output().unwrap();
    assert_eq!(o.status.code(), Some(87));
}
CL
is() {  # is <what is expected> <arguments>
  local want=$1 got; shift
  got=$("$clack" test --no-cache "$tmp/src/main.cl" -- "$@" 2>&1 | sed -E 's/ \([0-9]+ ns\)//; s/"duration_ns":[0-9]+/"duration_ns":0/' | tr '\n' '|') || true
  [ "$got" = "$want" ] && echo "ok   $*" || { echo "FAIL $*: expected '$want', got '$got'"; exit 1; }
}
is 'PASS one::tests::alpha|PASS one::tests::beta|PASS top|PASS inner::deep::beta|PASS inner::deep::gamma|IGNORED slow|PASS ends|PASS starts|7 passed; 0 failed; 1 ignored|'
is 'PASS one::tests::beta|PASS inner::deep::beta|2 passed; 0 failed|' beta
is 'PASS one::tests::alpha|1 passed; 0 failed|' --exact one::tests::alpha --test-threads 1
is '0 passed; 0 failed|' --exact alpha
is 'PASS slow|slow ran|1 passed; 0 failed|' --ignored --nocapture
is 'one::tests::alpha: test|inner::deep::gamma: test|' --list --skip beta --skip=top --skip slow alpha gamma
