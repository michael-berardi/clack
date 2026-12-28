#!/usr/bin/env bash
# WebAssembly: what crosses the border of a module, a program under WASI, its tests, and what is refused. It needs a clang that can compile
# for wasm32, wasm-ld and Node.js; without them it says so and checks only that Clack does too.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
here="$root/tests/trust/wasm"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-wasm.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
fail() { echo "wasm: $*" >&2; exit 1; }

cd "$tmp"
# The functions over the bits of a number, natively; below also in WebAssembly.
"$clack" run "$root/tests/trust/bits.cl" | cmp -s - "$root/tests/trust/bits.txt" || fail "bits of numbers, natively"

# Without the tools the message says what to install.
printf '#[no_mangle] pub extern "C" fn two() -> i32 { 2 }\n' > two.cl
if CLACK_WASM_CC=/nowhere/clang "$clack" build --target wasm32-unknown-unknown two.cl -o two.wasm 2> why; then fail "built without a compiler"; fi
grep -q 'CLACK_WASM_CC names `/nowhere/clang`' why || { cat why >&2; fail "no reason"; }
if ! "$clack" build --target wasm32-unknown-unknown two.cl -o two.wasm 2> why; then
    grep -Eq 'no C compiler that can compile for WebAssembly|wasm-ld is missing|is too old|names .* which is no' why || { cat why >&2; fail "cannot build"; }
    echo "wasm: skipped, no clang with wasm32 and wasm-ld here"; exit 0
fi
command -v node > /dev/null || { echo "wasm: built, not run: there is no Node.js here"; exit 0; }
unset CLACK_WASM_RUNNER

# A module of functions.
for how in "" "--release --strip"; do
    mkdir -p abi
    "$clack" build $how --target wasm32-unknown-unknown --crate-type cdylib --emit-loader abi/loader.mjs "$here/abi.cl" -o abi/abi.wasm
    cp "$here/abi.mjs" abi/
    [ "$(node abi/abi.mjs "$tmp/abi")" = "abi fine" ] || fail "abi $how"
done
# The name of the file may be any, and what cannot be told apart in the loader is refused.
"$clack" build --target wasm32-unknown-unknown --crate-type cdylib --emit-loader any.mjs two.cl -o $'a #1%\n b.wasm'
printf 'import { load } from "./any.mjs"; if ((await load()).two() !== 2) throw 1;\n' > use.mjs; node use.mjs || fail "a file with an odd name"
printf '#[no_mangle] pub extern "C" fn then() -> i32 { 2 }\n' > then.cl
if "$clack" build --target wasm32-unknown-unknown --crate-type cdylib --emit-loader then.mjs then.cl -o then.wasm 2> why; then fail "a function then"; fi; grep -q promise why || fail "why not then"
node -e 'const b=require("fs").readFileSync("two.wasm"),m=new WebAssembly.Module(b);if(WebAssembly.Module.imports(m).length)throw "imports";const e=new WebAssembly.Instance(m,{}).exports;if(e.two()!==2||!e.memory||!e.clack_alloc||!e.clack_free)throw "exports"' || fail "a small module"
size=$("$clack" build --release --strip --target wasm32-unknown-unknown two.cl -o small.wasm && wc -c < small.wasm)
[ "$size" -lt 6000 ] || fail "a function that gives 2 takes $size bytes"
# --release --strip with serde_json must link under LTO + --gc-sections without missing __start_clack_own.
cat > json_lto.cl <<'CL'
use serde_json::Value;
#[no_mangle] pub extern "C" fn has_ok(raw: &str) -> bool {
match serde_json::from_str::<Value>(raw) { Ok(v) => v.get("ok").and_then(|x| x.as_bool()).unwrap_or(false), Err(_) => false }
}
CL
"$clack" build --release --strip --target wasm32-unknown-unknown --crate-type cdylib --emit-loader json_lto.mjs json_lto.cl -o json_lto.wasm || fail "serde_json LTO wasm build"
node --input-type=module -e 'import { load } from "./json_lto.mjs"; const m = await load(); if (!m.has_ok("{\"ok\":true}") || m.has_ok("{\"ok\":false}")) process.exit(1);' || fail "serde_json LTO wasm run"

# A build with --no-cache leaves the runtime that others use.
"$clack" build --no-cache --target wasm32-unknown-unknown two.cl -o two.wasm; "$clack" build --no-cache --target wasm32-unknown-unknown two.cl -o two.wasm || fail "the second build with --no-cache"

# What needs a system is refused where it is used, however short the name of the function.
printf '#[no_mangle] pub extern "C" fn n() -> i64 { match std::fs::read_to_string("x") { Ok(s) => s.len() as i64, Err(_) => 0 } }\n' > files.cl
if "$clack" build --target wasm32-unknown-unknown files.cl -o files.wasm 2> why; then fail "files without a system"; fi
grep -q 'CL5012.*this needs files' why || { cat why >&2; fail "no CL5012"; }
printf 'fn main() {}\n' > main.cl
if "$clack" build --target wasm32-unknown-unknown main.cl -o main.wasm 2> why; then fail "a module without functions"; fi
grep -q 'no_mangle' why || fail "no way out for a program"

# A program: arguments, environment, input, files, clock, threads, and how it ends.
mkdir -p work && cd work
want='args ["a", "b c", "ü"]
env Ok("hi ü") true
stdin "line one\n" then 8 bytes
read "one\ntwo\ndrei ü\n"
dir ["b.txt"] 16 true
gone true
removed true
clock true true
map [("a", 1), ("b", 2), ("c", 1)] 1.414 0.30000000000000004
threads [0, 499500, 999000, 1498500]'
code=0; got=$(printf 'line one\nb a b\nc\n' | CLACK_SAYS='hi ü' "$clack" run --target wasm32-wasi "$here/world.cl" -- a 'b c' ü 2> err) || code=$?
[ "$code" = 7 ] || { cat err >&2; fail "exit status $code instead of 7"; }
[ "$got" = "$want" ] || { diff <(echo "$want") <(echo "$got") >&2 || true; fail "a program under WASI"; }
grep -q 'this goes to stderr' err || fail "stderr"
code=0; echo x | "$clack" run --target wasm32-wasi "$here/world.cl" -- a > out 2> err || code=$?
[ "$code" = 134 ] && grep -q 'world.cl:.*panic: index out of bounds: index 1 >= length 0' err || { cat err >&2; fail "a panic under WASI ends with $code"; }
[ -z "$(ls -A . | grep -Ev '^(out|err)$')" ] || { ls -lA >&2; fail "something was left in the folder"; }

# The programs of other tests say there what they say natively.
for name in bits patterns loops fields places references everyday json_parts tasks_futures tasks_generic tasks_values; do
    "$clack" run --target wasm32-wasi "$root/tests/trust/$name.cl" > out 2> err || true
    cmp -s out "$root/tests/trust/$name.txt" || { cat err >&2; diff "$root/tests/trust/$name.txt" out | head -5 >&2; fail "$name under WASI"; }
done

# What needs threads that really run side by side ends with a message, and never with a wrong answer or without an end.
code=0; "$clack" run --target wasm32-wasi "$root/tests/trust/tasks_arms.cl" > out 2> err || code=$?
[ "$code" = 134 ] && grep -q 'a WebAssembly module has one thread' err || { cat err >&2; fail "threads side by side end with $code"; }

# Tests: each in an instance of its own, so that one that panics or runs out of stack is one that failed.
cat > ../tests.cl <<'CL'
fn main() {}
#[test] fn adds() { println!("quiet"); assert_eq!(2 + 2, 4); }
#[test] fn fails() { println!("shown"); eprintln!("said"); assert!(1 > 2); }
#[test] #[ignore] fn later() { panic!("no"); }
#[test] #[should_panic(expected = "wrong way")] fn panics() { panic!("the wrong way"); }
#[test] #[should_panic(expected = "wrong way")] fn panics_otherwise() { println!("wrong way"); panic!("else"); }
#[test] fn deep() { assert!(down(0) > 0); }
fn down(n: i64) -> i64 { if n < 0 { 0 } else { 1 + down(n + 1) } }
CL
code=0; "$clack" test --target wasm32-wasi ../tests.cl > out 2> err || code=$?
[ "$code" = 1 ] || fail "failed tests end with $code"
[ "$(sed -E 's/ \([0-9]+ ns\)//; /^fatal: .*stack/d' out)" = 'PASS adds
FAIL fails
shown
IGNORED later
PASS panics
FAIL panics_otherwise
wrong way
FAIL deep
2 passed; 3 failed; 1 ignored' ] || { cat out err >&2; fail "tests under WASI"; }
grep -q '^said$' err && ! grep -q quiet out || fail "what the tests say"
"$clack" test --target wasm32-wasi ../tests.cl -- adds > out || fail "one test by its name"
"$clack" test --json --target wasm32-wasi ../tests.cl -- adds | python3 -I -c 'import json,sys; d=json.load(sys.stdin); assert (d["passed"],d["failed"])==(1,0) and d["tests"][0]["duration_ns"]>0' || fail "tests as JSON"
ls -d "$CLACK_CACHE_DIR"/.clack-* 2> /dev/null && fail "folders of tests were left"

# Bug #1 regression: bounded GC never partially evicts wasm-<sha>, and warm WASM builds refresh wasm-<sha>.
python3 - "$clack" "$tmp/wasm-gc" <<'PY'
import json, os, subprocess, sys, time
from pathlib import Path

clack = sys.argv[1]
work = Path(sys.argv[2])
work.mkdir(parents=True, exist_ok=True)
cache = work / 'cache'
env = dict(os.environ, CLACK_CACHE_DIR=str(cache), CLACK_CACHE_MAX_BYTES='0')

def run(*args):
    r = subprocess.run([clack, *args], env=env, capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, (args, r.returncode, r.stdout, r.stderr)
    return r.stdout

src1 = work / 'w1.cl'
src1.write_text('fn main() { println!("w1"); }\n')
src2 = work / 'w2.cl'
src2.write_text('fn main() { println!("w2"); }\n')
run('build', '--target', 'wasm32-wasi', str(src1), '-o', str(work / 'w1.wasm'))
wasm_dirs = list(cache.glob('wasm-*'))
assert len(wasm_dirs) == 1, wasm_dirs
wdir = wasm_dirs[0]
# Backdate all entries so --max-size can evict them, making clack_wasm.h oldest.
now = time.time()
for p in cache.rglob('*'):
    if p.is_file() and not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG':
        os.utime(p, (now - 3600, now - 3600))
os.utime(wdir / 'clack_wasm.h', (now - 7200, now - 7200))
total = json.loads(run('cache', 'stats', '--json'))['total_bytes']
# Target just below total: wasm-* must be evicted atomically (never partially missing clack_wasm.h).
run('cache', 'gc', '--max-size', str(max(1, total - 10000)), '--json')
if wdir.exists():
    assert (wdir / 'clack_wasm.h').is_file() and (wdir / 'clack_rt.h').is_file()
# Rebuilding a new WASM program must always succeed.
run('build', '--target', 'wasm32-wasi', str(src2), '-o', str(work / 'w2.wasm'))
wasm_dirs = list(cache.glob('wasm-*'))
assert len(wasm_dirs) == 1 and (wasm_dirs[0] / 'clack_wasm.h').is_file()
# Warm WASM runtime hit must refresh wasm-* via clack_cas_used().
old_t = now - 2*86400
for p in cache.rglob('*'):
    if not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG':
        os.utime(p, (old_t, old_t))
run('build', '--target', 'wasm32-wasi', str(src1), '-o', str(work / 'w1b.wasm'))
run('cache', 'gc', '--older-than', '1d', '--json')
assert wasm_dirs[0].is_dir() and (wasm_dirs[0] / 'clack_wasm.h').is_file()

# Recovery from an already-incomplete runtime (missing clack_wasm.h and sys/stat.h while .o files still exist).
wdir = wasm_dirs[0]
(wdir / 'clack_wasm.h').unlink()
(wdir / 'sys' / 'stat.h').unlink()
assert (wdir / 'clack_rt.o').is_file()
src3 = work / 'w3.cl'
src3.write_text('fn main() { println!("w3"); }\n')
run('build', '--target', 'wasm32-wasi', str(src3), '-o', str(work / 'w3.wasm'))
assert (wdir / 'clack_wasm.h').is_file() and not (wdir / 'clack_wasm.h').is_symlink()
assert (wdir / 'sys' / 'stat.h').is_file() and not (wdir / 'sys' / 'stat.h').is_symlink()

# Atomic tree eviction refuses wasm-<sha> containing a symlink without partially deleting sibling files.
outside_file = work / 'outside.txt'
outside_file.write_text('keep\n')
os.symlink(outside_file, wdir / 'sys' / 'evil.h')
for p in cache.rglob('*'):
    if not p.is_symlink() and not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG':
        os.utime(p, (old_t, old_t))
os.utime(wdir, (old_t, old_t))
run('cache', 'gc', '--max-size', '1', '--json')
run('cache', 'gc', '--older-than', '1d', '--json')
assert (wdir / 'clack_wasm.h').is_file() and (wdir / 'clack_rt.o').is_file()
assert (wdir / 'sys' / 'evil.h').is_symlink() and outside_file.read_text() == 'keep\n'
(wdir / 'sys' / 'evil.h').unlink()

# Symlinked subdir refusal: replacing wasm-<sha>/sys with a symlink fails closed and writes nothing into the target.
import shutil
victim_sub = work / 'victim_sub'
victim_sub.mkdir()
shutil.rmtree(wdir / 'sys')
os.symlink(victim_sub, wdir / 'sys')
src4 = work / 'w4.cl'
src4.write_text('fn main() { println!("w4"); }\n')
r_sub = subprocess.run([clack, 'build', '--target', 'wasm32-wasi', str(src4), '-o', str(work / 'w4.wasm')],
                       env=env, capture_output=True, text=True, timeout=60)
assert r_sub.returncode != 0, (r_sub.stdout, r_sub.stderr)
assert list(victim_sub.iterdir()) == [], list(victim_sub.iterdir())

# Symlinked runtime directory refusal: replacing wasm-<sha> itself with a symlink fails closed and writes nothing.
victim_dir = work / 'victim_dir'
victim_dir.mkdir()
(wdir / 'sys').unlink()
shutil.rmtree(wdir)
os.symlink(victim_dir, wdir)
r_dir = subprocess.run([clack, 'build', '--target', 'wasm32-wasi', str(src4), '-o', str(work / 'w4b.wasm')],
                       env=env, capture_output=True, text=True, timeout=60)
assert r_dir.returncode != 0, (r_dir.stdout, r_dir.stderr)
assert list(victim_dir.iterdir()) == [], list(victim_dir.iterdir())
PY
echo "wasm: fine"
