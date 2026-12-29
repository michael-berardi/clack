#!/usr/bin/env bash
# Regressions for Clack 0.10.12:
# - C1: stdout flushes before stderr/panic when captured (2>&1)
# - C2: `clack -e '...'` suggests stdin heredoc on shell-stripped quotes/escapes
# - C3: `std::fs::replace_once(path, old, new)` atomic exact-once edit with diagnostics
# - C4: `ReadDir`/`DirEntry` trait-bound errors attach `std::fs::read_dir_names(...)` hint
# - C5: `?` in `clack -e` / `fn main()` reports `operator '?' on an 'Err' value`, not `Result::unwrap()`
# - C6: raw string ending early on `"#` clarifies CL1001 message and triggers on trailing `#/$` too
set -euo pipefail
clack=${CLACK:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache"
cd "$work"
ulimit -c 0
fail() { echo "FAIL $*"; [ -f out ] && cat out; [ -f err ] && cat err; exit 1; }
refuse() {
    local rc=0
    "$@" >out 2>err || rc=$?
    [ "$rc" -ne 0 ] || fail "accepted $*"
    status=$rc
}
has() { grep -Fq -- "$1" err || fail "missing '$1' in err"; }
lacks() { if grep -Fq -- "$1" err; then fail "unexpected '$1' in err"; fi; }

# C1: stdout before eprintln! and panic! when merged into a pipe/file
for mode in '' --release; do
    rc=0
    "$clack" -e - $mode >merged 2>&1 <<'CL' || rc=$?
println!("line1");
println!("line2");
eprintln!("err1");
println!("line3");
panic!("boom");
CL
    [ "$rc" = 134 ] || fail "C1 ($mode) expected exit 134, got $rc"
    want=$(printf 'line1\nline2\nerr1\nline3\n<eval>:5: panic: boom')
    [ "$(cat merged)" = "$want" ] || { echo "GOT:"; cat merged; fail "C1 ($mode) ordering mismatch"; }
done

# C2: shell-stripped quotes in `clack -e '...'` get stdin heredoc hint; `clack -e -` does not
refuse "$clack" -e 'let s = "a\nb"; let _ = s.find(n);'
has "clack -e - <<'CL'"
refuse "$clack" -e 'let s = "a/b"; let _ = s.split(/);'
has "clack -e - <<'CL'"
refuse "$clack" -e - <<'CL'
let s = "a/b"; let _ = s.split(/);
CL
lacks "If the shell stripped quotes"

# C3: std::fs::replace_once
for mode in '' --release; do
    printf 'alpha\nbeta\ngamma\n' > sample.txt
    chmod 755 sample.txt
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) replace_once ok"
std::fs::replace_once("sample.txt", "beta", "BETA").unwrap();
let s = std::fs::read_to_string("sample.txt").unwrap();
assert_eq!(s, "alpha\nBETA\ngamma\n");
CL
    [ -x sample.txt ] || fail "C3 ($mode) lost executable bit"

    # 0 matches with first-line drift hint
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) 0 matches"
let e = std::fs::replace_once("sample.txt", "BETA\nwrong_second_line", "X").unwrap_err();
assert!(e.contains("expected 1 match, found 0"), "err={}", e);
assert!(e.contains("line 2"), "err={}", e);
CL

    # Multiple matches report line numbers
    printf 'dup\nmid\ndup\n' > dup.txt
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) multi matches"
let e = std::fs::replace_once("dup.txt", "dup", "X").unwrap_err();
assert!(e.contains("expected 1 match, found 2"), "err={}", e);
assert!(e.contains("lines 1, 3"), "err={}", e);
CL

    # Empty search text rejected
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) empty search"
let e = std::fs::replace_once("dup.txt", "", "X").unwrap_err();
assert!(e.contains("must not be empty"), "err={}", e);
CL

    # Sliced (non-NUL-terminated) path preserves mode
    printf 'one\ntwo\n' > sliced.txt
    chmod 755 sliced.txt
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) sliced path"
use std::fs::replace_once;
let s = String::from("sliced.txt.bak");
replace_once(s.strip_suffix(".bak").unwrap(), "two", "TWO").unwrap();
assert_eq!(std::fs::read_to_string("sliced.txt").unwrap(), "one\nTWO\n");
CL
    [ -x sliced.txt ] || fail "C3 ($mode) sliced path lost executable bit"

    # Symlink target is edited in place and symlink is preserved
    printf 'hello\n' > target.txt
    ln -sf target.txt link.txt
    "$clack" -e - $mode >out 2>err <<'CL' || fail "C3 ($mode) symlink"
std::fs::replace_once("link.txt", "hello", "world").unwrap();
CL
    [ -L link.txt ] || fail "C3 ($mode) replaced symlink with regular file"
    [ "$(cat target.txt)" = "world" ] || fail "C3 ($mode) did not update symlink target"
done

# C4: trait-bound error on Result<DirEntry, Error> attaches read_dir_names hint
mkdir -p dir_c4; touch dir_c4/x
refuse "$clack" -e - <<'CL'
use std::path::Path;
for e in std::fs::read_dir("dir_c4").unwrap() {
    let _ = Path::new(&e);
}
CL
has 'std::fs::read_dir_names(...)'

# C4 negative: user types named DirEntry or ReadDir must NOT trigger Rust std hint
refuse "$clack" -e - <<'CL'
struct DirEntry(i64);
fn need_clone<T: Clone>(x: T) -> T { x.clone() }
fn main() { let _ = need_clone(DirEntry(1)); }
CL
lacks 'Rust std mode'
has 'need_clone'

refuse "$clack" -e - <<'CL'
struct ReadDir { n: i64 }
fn main() { let _x: i64 = ReadDir { n: 1 }; }
CL
lacks 'Rust std mode'

# C3 WASI: replace_once works on wasm32-wasi without failing on fchmod ENOSYS
if command -v node >/dev/null 2>&1; then
    cat > wasi_rep.cl <<'CL'
fn main() {
    std::fs::write("wasi_f.txt", "before\n").unwrap();
    std::fs::replace_once("wasi_f.txt", "before", "after").unwrap();
    println!("{}", std::fs::read_to_string("wasi_f.txt").unwrap().trim());
}
CL
    if "$clack" build --target wasm32-wasi wasi_rep.cl -o wasi_rep.wasm >out 2>err; then
        node -e 'const fs=require("fs"),{WASI}=require("wasi");const w=new WASI({version:"preview1",preopens:{".":"."}});const m=new WebAssembly.Module(fs.readFileSync("wasi_rep.wasm"));const i=new WebAssembly.Instance(m,w.getImportObject());w.start(i);' >out 2>err || fail "C3 WASI run"
        [ "$(cat out)" = "after" ] || fail "C3 WASI output: $(cat out)"
    fi
fi

# C5: `?` in eval / fn main() reports operator `?`, not Result::unwrap()
for mode in '' --release; do
    refuse "$clack" -e - $mode <<'CL'
let _ = std::fs::read_to_string("no_such_file_c5.txt")?;
CL
    [ "$status" = 134 ] || fail "C5 ($mode) expected exit 134, got $status"
    has 'operator `?` on an `Err` value'
    lacks 'Result::unwrap()'
done

# C6: raw string ending early on `"#` clarifies primary CL1001 message and triggers on trailing $/#
refuse "$clack" -e - <<'CL'
let s = r#"<a href="#$bad</a>"#;
CL
has 'raw string may have ended early'
has 'r##".."##'
refuse "$clack" -e - <<'CL'
let s = r#"<a href="#x">$bad</a>"#;
CL
has 'r##".."##'

echo 'ok   v0.10.12 fixes (C1-C6)'
