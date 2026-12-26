#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CLACK="${CLACK:-$ROOT/build/clack}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

pass=0
fail() { echo "FAIL: $*" >&2; exit 1; }
ok() { echo "  ok: $*"; pass=$((pass + 1)); }

# 1. --diff-opt with args + --json
cat << 'CL' > "$WORK/diff_ok.cl"
fn main() {
    let args = std::env::args();
    let mut sum: i64 = 0;
    for i in 0..200 { sum += i * 3; }
    println!("args={} sum={}", args.len(), sum);
}
CL
out="$("$CLACK" run --diff-opt "$WORK/diff_ok.cl" -- alpha beta)"
[ "$out" = "args=3 sum=59700" ] || fail "--diff-opt output mismatch: $out"
j="$("$CLACK" run --diff-opt --json "$WORK/diff_ok.cl" -- alpha beta)"
echo "$j" | grep -q '"status":"match"' || fail "--diff-opt --json missing match: $j"
ok "--diff-opt match & --json"

# 2. --diff-opt with deterministic panic (must agree on exit code & stderr)
cat << 'CL' > "$WORK/diff_panic.cl"
fn main() {
    let v: Vec<i64> = vec![1, 2, 3];
    let i: usize = 5;
    println!("{}", v[i]);
}
CL
jp="$("$CLACK" run --diff-opt --json "$WORK/diff_panic.cl")"
echo "$jp" | grep -q '"status":"match"' || fail "--diff-opt panic should match: $jp"
ok "--diff-opt deterministic panic equivalence"

# 3. --diff-opt enforces timeout even when child closes stdout/stderr, and fails inconclusive on idle stdin pipe
cat << 'CL' > "$WORK/diff_hang.cl"
extern "C" { #[axiom] fn close(fd: i32) -> i32; #[axiom] fn sleep(s: u32) -> u32; }
fn main() {
    unsafe { close(1); close(2); sleep(10); }
}
CL
set +e
jh="$(CLACK_DIFF_TIMEOUT=1 "$CLACK" run --diff-opt --json "$WORK/diff_hang.cl")"
rc_h=$?
set -e
[ "$rc_h" -eq 2 ] || fail "--diff-opt closed-stdio hang must exit 2, got $rc_h ($jh)"
echo "$jh" | grep -q '"timed_out":true' || fail "--diff-opt hang must time out: $jh"
ok "--diff-opt timeout after stdio close"

# 4. --diff-opt with broken CLACK_RUNNER must return inconclusive (never false match on exit 127)
set +e
jr="$(CLACK_RUNNER=/nonexistent/clack-runner-xyz "$CLACK" run --diff-opt --json "$WORK/diff_ok.cl")"
rc_r=$?
set -e
[ "$rc_r" -eq 2 ] || fail "--diff-opt exec failure must exit 2, got $rc_r ($jr)"
echo "$jr" | grep -q '"status":"inconclusive"' || fail "--diff-opt exec failure must be inconclusive: $jr"
ok "--diff-opt exec failure reports inconclusive"

# 5. check --fix --dry-run, check --fix, and same-line syntax error stays suggestion (applies:false)
cat << 'CL' > "$WORK/fix_semi.cl"
fn main() {
    let a = 10
    let b = 20
    println!("{}", a + b);
}
CL
orig="$(cat "$WORK/fix_semi.cl")"
jdiag="$("$CLACK" check --json "$WORK/fix_semi.cl" || true)"
echo "$jdiag" | grep -q '"applies":true' || fail "missing applies:true in check --json: $jdiag"
"$CLACK" check --fix --dry-run "$WORK/fix_semi.cl" > "$WORK/diff.txt" 2>/dev/null
[ "$(cat "$WORK/fix_semi.cl")" = "$orig" ] || fail "--dry-run modified file"
grep -q "+    let a = 10;" "$WORK/diff.txt" || fail "--dry-run missing expected diff"
jfix="$("$CLACK" check --fix --json "$WORK/fix_semi.cl")"
echo "$jfix" | grep -q '"applied":1' || echo "$jfix" | grep -q '"applied":2' || fail "--fix did not apply: $jfix"
"$CLACK" check --fix "$WORK/fix_semi.cl" >/dev/null 2>&1 || true
res="$("$CLACK" run "$WORK/fix_semi.cl")"
[ "$res" = "30" ] || fail "fixed program output wrong: $res"
ok "check --fix --dry-run & --fix"

# Same-line missing operator (`let total = a b;`) must NOT auto-apply
cat << 'CL' > "$WORK/fix_sameline.cl"
fn main() {
    let a = 3;
    let b = 4;
    let total = a b;
    println!("{}", total);
}
CL
jsl="$("$CLACK" check --json "$WORK/fix_sameline.cl" || true)"
echo "$jsl" | grep -q '"applies":false' || fail "same-line CL2001 must have applies:false: $jsl"
orig_sl="$(cat "$WORK/fix_sameline.cl")"
"$CLACK" check --fix "$WORK/fix_sameline.cl" >/dev/null 2>&1 || true
[ "$(cat "$WORK/fix_sameline.cl")" = "$orig_sl" ] || fail "same-line CL2001 was wrongly auto-fixed"
ok "check --fix refuses same-line semicolon rewrite"

# Symlinked source preserves symlink and updates target
cat << 'CL' > "$WORK/real_fix.cl"
fn main() {
    let v = 99
    println!("{}", v);
}
CL
ln -s "$WORK/real_fix.cl" "$WORK/link_fix.cl"
"$CLACK" check --fix "$WORK/link_fix.cl" >/dev/null 2>&1
[ -L "$WORK/link_fix.cl" ] || fail "symlink was replaced by a regular file"
grep -q "let v = 99;" "$WORK/real_fix.cl" || fail "symlink target was not updated"
ok "check --fix updates symlink target without breaking symlink"

# CL5001 shadowed constant suggestion stays applies:false
cat << 'CL' > "$WORK/fix_shadow.cl"
const LIMIT: i64 = 10;
fn main() {
    let x: i64 = 5;
    match x {
        mut LIMIT => println!("{}", LIMIT),
    }
}
CL
jsh="$("$CLACK" check --json "$WORK/fix_shadow.cl" || true)"
echo "$jsh" | grep -q '"applies":false' || fail "CL5001 must have applies:false: $jsh"
orig_sh="$(cat "$WORK/fix_shadow.cl")"
jshfix="$("$CLACK" check --fix --json "$WORK/fix_shadow.cl" || true)"
echo "$jshfix" | grep -q '"applied":0' || fail "CL5001 suggestion must not auto-apply: $jshfix"
echo "$jshfix" | grep -q '"skipped_suggestions":1' || fail "CL5001 should count skipped suggestion: $jshfix"
[ "$(cat "$WORK/fix_shadow.cl")" = "$orig_sh" ] || fail "CL5001 file was modified"
ok "check --fix skips applies:false suggestions"

# check --fix --strict reports remaining_errors > 0 accurately
cat << 'CL' > "$WORK/unproved.cl"
fn bad(x: i64) -> i64 ensures { result > 0 } { x }
fn main() { println!("{}", bad(1)); }
CL
set +e
jst="$("$CLACK" check --fix --strict --dry-run --json "$WORK/unproved.cl")"
rc_st=$?
set -e
[ "$rc_st" -ne 0 ] || fail "check --fix --strict must fail on unproved ensures"
echo "$jst" | grep -q '"remaining_errors":1' || fail "check --fix --strict lost remaining_errors: $jst"
ok "check --fix --strict preserves verification errors"

# 6. --emit-facts JSON (build & check) with real checks_kept / passes / refusals
"$CLACK" build --release --emit-facts "$WORK/facts.json" -o "$WORK/spec_bin" "$ROOT/bench/suite/spectralnorm/main.clack"
grep -q '"schema_version"' "$WORK/facts.json" || fail "facts missing schema_version"
grep -q '"reduction_unroll_jam"' "$WORK/facts.json" || fail "facts missing reduction_unroll_jam pass"
grep -q '"checks_kept":[1-9]' "$WORK/facts.json" || fail "facts missing non-zero checks_kept"
"$CLACK" check --release --emit-facts "$WORK/check_facts.json" "$WORK/diff_ok.cl"
[ -f "$WORK/check_facts.json" ] || fail "check --emit-facts did not write file"
ok "--emit-facts build & check JSON with checks & passes"

# 7. --opt-size builds and runs identically
"$CLACK" build --release --opt-size -o "$WORK/diff_ok_sz" "$WORK/diff_ok.cl"
out_sz="$("$WORK/diff_ok_sz" alpha beta)"
[ "$out_sz" = "args=3 sum=59700" ] || fail "--opt-size wrong output: $out_sz"
ok "--opt-size build & run"

# 8. --pgo-train builds cleanly and emits single JSON doc under --json (when clang + llvm-profdata present)
have_pgo=0
if command -v clang >/dev/null 2>&1 && (command -v llvm-profdata >/dev/null 2>&1 || xcrun -f llvm-profdata >/dev/null 2>&1); then
    have_pgo=1
fi
if [ "$have_pgo" -eq 1 ]; then
    jpgo="$("$CLACK" build --release --pgo-train --json -o "$WORK/diff_ok_pgo" "$WORK/diff_ok.cl" -- alpha beta)"
    # Single valid JSON document, no interleaved program stdout
    echo "$jpgo" | grep -qv "args=3" || fail "--pgo-train --json leaked training stdout: $jpgo"
    [ "$(echo "$jpgo" | wc -l | tr -d ' ')" -eq 1 ] || fail "--pgo-train --json emitted multiple docs: $jpgo"
    out_pgo="$("$WORK/diff_ok_pgo" alpha beta)"
    [ "$out_pgo" = "args=3 sum=59700" ] || fail "--pgo-train wrong output: $out_pgo"
    ok "--pgo-train build, run & --json cleanliness"
else
    echo "  skip: --pgo-train (clang or llvm-profdata not installed)"
fi


# 9. Multiline raw string followed on same ending line by identifier stays applies:false
cat << 'CL' > "$WORK/multiline.cl"
fn main() {
    let s = r"one
two" other;
    println!("{}", s);
}
CL
jml="$("$CLACK" check --json "$WORK/multiline.cl" || true)"
echo "$jml" | grep -q '"applies":false' || fail "multiline same-end-line CL2001 must have applies:false: $jml"
ok "multiline raw string CL2001 stays applies:false"

# 10. verify --emit-facts writes facts JSON
"$CLACK" verify --release --emit-facts "$WORK/vfacts.json" "$WORK/diff_ok.cl"
[ -f "$WORK/vfacts.json" ] && grep -q '"functions":\[' "$WORK/vfacts.json" || fail "verify --emit-facts failed"
ok "verify --emit-facts"

# 11. --diff-opt with CLACK_RUNNER=/usr/bin/env matches even when printing argv[0]
cat << 'CL' > "$WORK/argv0.cl"
fn main() {
    let args = std::env::args();
    println!("{}", args[0]);
}
CL
jenv="$(CLACK_RUNNER=/usr/bin/env "$CLACK" run --diff-opt --json "$WORK/argv0.cl")"
echo "$jenv" | grep -q '"status":"match"' || fail "CLACK_RUNNER=/usr/bin/env argv0 mismatch: $jenv"
ok "--diff-opt CLACK_RUNNER identical argv[0]"

# 12. check --fix --dry-run --json with impossible --emit-facts reports remaining_errors >= 1
set +e
jbad="$("$CLACK" check --fix --dry-run --json --emit-facts /nonexistent/dir/facts.json "$WORK/diff_ok.cl" 2>/dev/null)"
rc_bad=$?
set -e
[ "$rc_bad" -ne 0 ] || fail "impossible --emit-facts path must fail"
echo "$jbad" | grep -q '"remaining_errors":1' || fail "failed report export must report remaining_errors:1: $jbad"
ok "check --fix --json reports driver export failure"

# 13. --opt-size --emit-facts reports exact check count (no double-counting in both_ways)
cat << 'CL' > "$WORK/exact_checks.cl"
fn sum_vec(v: &Vec<i64>, n: usize) -> i64 {
    let mut s: i64 = 0;
    for i in 0..n { s += v[i]; }
    s
}
fn main() {
    let v = vec![1, 2, 3];
    println!("{}", sum_vec(&v, 3));
}
CL
"$CLACK" build --release --opt-size --emit-facts "$WORK/exact_facts.json" -o "$WORK/exact_bin" "$WORK/exact_checks.cl"
grep -q '"name":"sum_vec".*"checks_kept":2,"checks_elided":0' "$WORK/exact_facts.json" || fail "exact checks_kept mismatch: $(cat "$WORK/exact_facts.json")"
ok "--opt-size --emit-facts exact check count (no double-count)"

# 14. check --fix --json on missing file exits non-zero and reports remaining_errors:1
set +e
jmiss="$("$CLACK" check --fix --json "$WORK/does_not_exist.cl" 2>/dev/null)"
rc_miss=$?
set -e
[ "$rc_miss" -ne 0 ] || fail "check --fix on missing file must fail"
echo "$jmiss" | grep -q '"remaining_errors":1' || fail "missing file must report remaining_errors:1: $jmiss"
ok "check --fix --json missing file reports remaining_errors:1"

echo "PASS: all $pass tooling feature tests passed"
