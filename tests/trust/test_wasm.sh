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
echo "wasm: fine"
