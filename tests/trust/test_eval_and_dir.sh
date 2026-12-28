#!/usr/bin/env bash
# Eval, the two forms of read_dir, and the diagnostics a short program sees.
set -euo pipefail
clack=${CLACK:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache"
cd "$work"
ulimit -c 0
fail() { echo "FAIL $*"; cat out err; exit 1; }
refuse() {
    local rc=0
    "$@" >out 2>err || rc=$?
    [ "$rc" -ne 0 ] || fail "accepted $*"
    status=$rc
}
has() { grep -Fq -- "$1" err || fail "missing $1"; }
lacks() { if grep -Fq -- "$1" err; then fail "unexpected $1"; fi; }

for cmd in -e eval; do
    refuse "$clack" "$cmd" 'println!("ignored");' myarg
    [ "$status" = 2 ] && [ ! -s out ] || fail "extra positional argument after $cmd"
    has 'use --'; has myarg
    "$clack" "$cmd" - -- myarg >out 2>err <<'CL' || fail "$cmd from stdin"
// Quoted heredoc: no shell escapes, with two leading inner attributes.
#![rust_std]
#![forbid(unsafe_code)]
let mut s = String::new();
s.push('x');
println!("{}:{}", s, std::env::args().count());
CL
    [ "$(cat out)" = x:2 ] || fail "$cmd program arguments"
done
"$clack" eval - >out 2>err <<'CL' || fail 'whole program from stdin'
#![rust_std]
fn main() { println!("whole"); }
CL
[ "$(cat out)" = whole ] || fail 'wrapped a whole program'
refuse "$clack" -e $'#![rust_std]\nlet x: i64 = "bad";'
has '--> <eval>:2:'; lacks 'cas/eval'

mkdir files; touch files/b files/a
for mode in '' --release; do
    "$clack" -e '#![rust_std] let d = std::fs::read_dir("files").unwrap(); println!("{}", d.count());' $mode >out 2>err || fail 'inner attribute on a snippet'
    [ "$(cat out)" = 2 ] || fail 'Rust entry count'
    "$clack" -e 'let mut v = std::fs::read_dir_names("files").unwrap(); v.sort(); println!("{}:{}", v[0], v[1]);' $mode >out 2>err || fail 'plain names'
    [ "$(cat out)" = a:b ] || fail 'plain filenames'
    "$clack" -e - $mode >out 2>err <<'CL' || fail 'names with Path'
use std::path::Path;
let result: Result<Vec<String>, String> = std::fs::read_dir_names(Path::new("files"));
let mut names = result.unwrap();
names.sort();
let mut entries = Vec::new();
for entry in std::fs::read_dir("files").unwrap() {
    entries.push(entry.unwrap().file_name().to_string_lossy().to_string());
}
entries.sort();
assert_eq!(names, entries);
println!("{}:{}", names[0], names[1]);
CL
    [ "$(cat out)" = a:b ] || fail 'filenames with Path'
    "$clack" -e '#![rust_std] let e: String = std::fs::read_dir_names("absent").unwrap_err(); println!("{}", e);' $mode >out 2>err || fail 'names error'
    grep -Fq absent out || fail 'directory error lost its path'
done
for code in \
    'let mut v: Vec<_> = std::fs::read_dir("files").unwrap().collect(); v.sort();' \
    'let x: String = std::fs::read_dir("files").unwrap();' \
    'for e in std::fs::read_dir("files").unwrap() { let x: String = e; }' \
    'for e in std::fs::read_dir("files").unwrap() { println!("{:x}", e); }'; do
    refuse "$clack" -e "use std::path::Path; $code"
    has 'Rust std mode'; has '#![rust_std]'; has 'importing std::path::Path'
    has 'std::fs::read_dir_names(...)'; has 'entry?.file_name()'
done

refuse "$clack" -e 'let a: String = "a".chars().collect(); let mut out = String::new(); out.push(n);'
has 'error[CL3005]'; has 'note: n'; lacks CL3003
"$clack" -e 'let a: String = "a".chars().collect(); assert_eq!("a b".splitn(2, char::is_whitespace).count(), 2);' >out 2>err || fail 'real char predicate'
for mode in '' --release; do
    refuse "$clack" -e $'let v = vec![1];\nprintln!("{}", v[6]);' $mode
    [ "$status" = 134 ] && [ "$(cat err)" = '<eval>:2: panic: index out of bounds: index 6 >= length 1' ] || fail "where a panic of eval $mode is"
done
# The same text as a file is another program: it says where that is.
printf 'fn main() {\n    let v = vec![1];\n    println!("{}", v[6]);\n}\n' > whole.clack
refuse "$clack" -e "$(cat whole.clack)"; has '<eval>:3: panic:'
kept=$(grep -rlF 'let v = vec![1];' "$CLACK_CACHE_DIR" --include='*.clack' | while read -r f; do cmp -s <(cat whole.clack) <(sed '$d' "$f") && echo "$f"; cmp -s whole.clack "$f" && echo "$f"; done | head -1 || true)
[ -n "$kept" ] || fail 'no kept source'
refuse "$clack" run "$kept"; lacks '<eval>'
refuse "$clack" -e 'std::io::read_to_string();'
has 'error[CL3006]'; has 'std::io::read_to_string`: expected 1, got 0'; lacks 'io__read_to_string'; has 'std::io::read_stdin()'
refuse "$clack" -e 'std::fs::read_dir_names("files", "extra");'
has 'error[CL3006]'; has 'std::fs::read_dir_names`: expected 1, got 2'
refuse "$clack" -e 'println("hello");'
has 'error[CL6001]: Did you mean `println!(...)`?'; lacks 'cannot lower'
refuse "$clack" verify --verify-strict
has 'use --strict'
"$clack" --help >out
grep -Fq '.clack-out/<name>' out || fail 'default output in help'

# Ask the system linker for the runtime so a prebuilt one cannot mask the error.
echo 'fn main() {}' > main.cl
refuse env HOME= LOCALAPPDATA= CLACK_CACHE_DIR= CLACK_LINKER=system "$clack" build main.cl -o app
has 'missing cache root'; has CLACK_CACHE_DIR; lacks CLACK_ROOT_DIR
mkdir -p root/runtime/clack_rt.c; touch root/runtime/clack_rt.h
refuse env CLACK_ROOT_DIR="$work/root" CLACK_LINKER=system "$clack" build main.cl -o app
has "cannot read runtime file $work/root/runtime/clack_rt.c"; has CLACK_ROOT_DIR; lacks 'missing cache root'
echo 'ok   eval, read_dir_names and diagnostics'
