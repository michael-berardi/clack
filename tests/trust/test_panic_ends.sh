#!/usr/bin/env bash
# How a panic ends a program: status 134 and no signal, so that the system writes no crash report; the reason comes last; and a backtrace,
# where it is asked for, names who called.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
work=$(mktemp -d "${TMPDIR:-/tmp}/clack-panic.XXXXXX"); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache"; unset CLACK_BACKTRACE CLACK_ABORT_ON_PANIC
cd "$work"; ulimit -c 0
fail() { echo "FAIL $*"; cat out err 2>/dev/null || true; exit 1; }
cat > p.cl <<'CL'
fn second(v: &Vec<i64>, at: usize) -> i64 { let x = v[at]; println!("{}", x); x + 1 }
fn unwraps(o: Option<i64>) -> i64 { let x = o.unwrap(); println!("{}", x); x + 1 }
fn expects(r: Result<i64, String>) -> i64 { let x = r.expect("a number"); println!("{}", x); x + 1 }
fn main() {
    println!("before");
    let v = vec![1];
    match std::env::args().count() {
        1 => println!("{}", second(&v, 6)),
        2 => println!("{}", unwraps(None)),
        _ => println!("{}", expects(Err("none".to_string()))),
    }
}
CL
cat > checks.cl <<'CL'
use std::cell::RefCell;
fn divides(a: i64, b: i64) -> i64 { let x = a / b; println!("{}", x); x + 1 }
fn rest(a: i64, b: i64) -> i64 { let x = a % b; println!("{}", x); x + 1 }
fn adds(a: i64) -> i64 { let x = a + 1; println!("{}", x); x }
fn subtracts(a: i64) -> i64 { let x = a - 2; println!("{}", x); x }
fn multiplies(a: i64) -> i64 { let x = a * 2; println!("{}", x); x }
fn negates(a: i64) -> i64 { let x = -a; println!("{}", x); x }
fn shifts(a: i64, n: u32) -> i64 { let x = a << n; println!("{}", x); x }
fn cuts(s: &str, n: usize) -> i64 { let x = &s[..n]; println!("{}", x); 1 }
fn lends(c: &RefCell<i64>) -> i64 { let a = c.borrow_mut(); let b = c.borrow_mut(); println!("{} {}", a, b); 1 }
fn reads(c: &RefCell<i64>) -> i64 { let a = c.borrow_mut(); let b = c.borrow(); println!("{} {}", a, b); 1 }
fn equals(a: i64) -> i64 { assert_eq!(a, 3); println!("x"); a }
fn asserts(a: i64) -> i64 { assert!(a == 3); println!("x"); a }
fn main() {
    let c = RefCell::new(1); let big = 9223372036854775807; let small = -9223372036854775807;
    let n = match std::env::args().nth(1).unwrap().as_str() {
        "divides" => divides(1, 0), "rest" => rest(1, 0), "adds" => adds(big), "subtracts" => subtracts(small), "multiplies" => multiplies(big),
        "negates" => negates(small - 1), "shifts" => shifts(1, 70), "cuts" => cuts("\u{e9}", 1), "lends" => lends(&c), "reads" => reads(&c), "equals" => equals(1),
        _ => asserts(1),
    };
    println!("{}", n);
}
CL
cat > ends.cl <<'CL'
#![rust_std]
use std::os::unix::process::ExitStatusExt;
use std::process::{Command, Stdio};
fn main() {
    let s = Command::new("./p").stdout(Stdio::null()).stderr(Stdio::null()).status().unwrap();
    println!("{:?} {:?}", s.code(), s.signal());
}
CL
"$clack" build -o ends ends.cl
names=0  # with musl there is no backtrace
if [ "$(uname -s)" = Darwin ] || ldd --version 2>&1 | grep -qi 'glibc\|gnu libc'; then names=1; fi
for mode in '' --release; do
    "$clack" build $mode -o p p.cl
    rc=0; ./p > out 2> err || rc=$?
    [ "$rc" = 134 ] && [ "$(cat out)" = before ] && [ "$(cat err)" = 'p.cl:1: panic: index out of bounds: index 6 >= length 1' ] || fail "a panic $mode ends with $rc"
    [ "$(./ends)" = 'Some(134) None' ] || fail "a panic $mode is a signal: $(./ends)"
    [ "$(CLACK_ABORT_ON_PANIC=1 ./ends)" = 'None Some(6)' ] || fail "CLACK_ABORT_ON_PANIC $mode"
    [ "$(CLACK_ABORT_ON_PANIC=0 ./ends)" = 'Some(134) None' ] || fail "CLACK_ABORT_ON_PANIC=0 $mode"
    for how in ':p.cl:1: panic: index out of bounds: index 6 >= length 1:second' 'x:p.cl:2: panic: called `Option::unwrap()` on a `None` value:unwraps' 'x y:p.cl:3: panic: a number: "none":expects'; do
        args=${how%%:*}; rest=${how#*:}; name=${rest##*:}; reason=${rest%:*}
        # shellcheck disable=SC2086
        CLACK_BACKTRACE=1 ./p $args > out 2> err || true
        [ "$(tail -1 err)" = "$reason" ] || fail "the reason is not last $mode"
        if [ $names = 1 ]; then
            grep -q '^stack backtrace:$' err || fail "no backtrace $mode"
            if grep -Eq 'clack_panic|clack_fatal|stop_with|cl_json|clack_bounds' err; then fail "the runtime's own frames $mode"; fi
            if [ -z "$mode" ]; then sed -n 2p err | grep -q "clack_user_$name " || fail "not who called"; fi
        fi
    done
done
# The first line is of the function that panicked, whichever check of the runtime found it, and whatever the program is called.
if [ $names = 1 ]; then
    for name in clack_fail_demo 'a (clack_panic 0x1 b'; do
        "$clack" build -o "$name" checks.cl
        for f in divides rest adds subtracts multiplies negates shifts cuts lends reads equals asserts; do
            CLACK_BACKTRACE=1 "./$name" $f > out 2> err || true
            [ "$(sed -n 1p err)" = 'stack backtrace:' ] || fail "no backtrace in $name: $f"
            sed -n 2p err | grep -q "clack_user_$f " || fail "another function is first in $name: $f"
            grep -q 'clack_user_main ' err || fail "no main in $name: $f"
        done
    done
fi
echo 'ok   a panic ends with 134, says why last, and names who called'
