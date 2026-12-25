#!/usr/bin/env bash
# What a build keeps for the next one is only used for the same question, and only when it is whole.
set -euo pipefail
CLACK="${CLACK:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache"
fail() { echo "kept builds: $*" >&2; exit 1; }
cd "$W"

# The runtime beside the compiler was changed.
mkdir root; cp -R "$ROOT/runtime" root/
echo 'fn main() { println!("v1"); }' > a.cl
CLACK_ROOT_DIR="$W/root" "$CLACK" build --release -o a a.cl; [ "$(./a 2>&1)" = v1 ] || fail "first build"
printf '\n__attribute__((constructor)) static void hey(void) { fputs("changed\\n", stderr); }\n' >> root/runtime/clack_rt.c
CLACK_ROOT_DIR="$W/root" "$CLACK" build --release -o a a.cl; [ "$(./a 2>&1 | sort | tr '\n' ' ')" = "changed v1 " ] || fail "a changed runtime was not used"

# The same program is the same bytes, whoever built it first and wherever it goes.
echo 'fn main() { println!("same"); }' > b.cl
[ "$("$CLACK" run --release b.cl)" = same ] || fail "run"
"$CLACK" build --release -o one b.cl; "$CLACK" build --release --no-cache -o two b.cl
cmp one two || fail "a build depends on what was built before it"

# Running a program again and again leaves nothing more behind.
count() { find "$CLACK_CACHE_DIR" -type f | wc -l | tr -d ' '; }
n="$(count)"; for _ in 1 2 3; do "$CLACK" run --release b.cl > /dev/null; done
[ "$(count)" = "$n" ] || fail "each run leaves a file in the cache"

# A kept program that was cut short is built again.
for f in "$CLACK_CACHE_DIR"/bin-*; do head -c 5000 "$f" > cut; cat cut > "$f"; done
rm one; "$CLACK" build --release -o one b.cl; [ "$(./one)" = same ] || fail "a damaged build was used"
cmp one two || fail "a damaged build was used"

# A library that changes while it is linked is not kept under what it was.
if command -v cc > /dev/null && command -v ar > /dev/null; then
    mkdir lib; cd lib
    for v in 1 2; do echo "long long ver(void) { return $v; }" > "v$v.c"; cc -c "v$v.c" -o ver.o; rm -f "v$v.a"; ar rcs "v$v.a" ver.o; done
    cp v1.a libv.a
    mkdir src; printf 'extern "C" { #[axiom] fn ver() -> i64; }\nfn main() { println!("{}", unsafe { ver() }); }\n' > src/main.cl
    printf '[package]\nname = "tool"\nversion = "0.1.0"\nentry = "src/main.cl"\n\n[build]\nlink_libs = ["libv.a"]\n' > clack.toml
    printf '#!/bin/sh\ncase " $* " in *libv.a*) [ -f swapped ] || { touch swapped; cp v2.a libv.a; } ;; esac\nexec cc "$@"\n' > slow; chmod +x slow
    CC="$PWD/slow" "$CLACK" build -o tool . > /dev/null; [ -f swapped ] || fail "the library was not swapped"
    cp v1.a libv.a; CC="$PWD/slow" "$CLACK" build -o tool . > /dev/null
    [ "$(./tool)" = 1 ] || fail "a library that changed during the build was kept: $(./tool)"
    cd ..
fi

# Debugging information belongs to this source in this folder, and a debugger finds a line by it.
if [ "$(uname)" = Darwin ]; then
    lines() { dwarfdump --debug-line "$1.dSYM" | awk '$1 ~ /^0x/ { print $2 }' | sort -n | tail -1; }
    printf 'fn add(a: i64, b: i64) -> i64 { a ^ b }\nfn main() { println!("{}", add(1, 2)); }\n' > x.cl; cp x.cl keep
    "$CLACK" build -o x x.cl; was="$(lines x)"
    { printf '\n\n\n\n\n\n\n\n\n\n'; cat keep; } > x.cl; "$CLACK" build -o x x.cl
    cp keep x.cl; "$CLACK" build -o x x.cl
    [ "$(lines x)" = "$was" ] || fail "debugging information of another source"
    mkdir other; cp keep other/x.cl; cd other; "$CLACK" build -o x x.cl
    dwarfdump --debug-info x.dSYM | grep -q "DW_AT_comp_dir.*/other\"" || dwarfdump --debug-info x.dSYM | grep -q "/other/" || fail "debugging information of another folder: $(dwarfdump --debug-info x.dSYM | grep -m1 comp_dir)"
    cd ..
    dwarfdump --verify x.dSYM > /dev/null || fail "debugging information is damaged"
    at="0x$(nm x | awk '/ _?clack_user_add$/ { print $1 }')"
    dwarfdump --lookup "$at" x.dSYM | grep -q "x.cl" || fail "no line for an address"
    dwarfdump --debug-aranges x.dSYM | grep -q "Address Range Header" || fail "no table of addresses: lldb needs it"
fi
# A C compiler that does not take an option meant for speed only: the program is built without it, and nothing is said.
printf '#!/bin/sh\nfor a in "$@"; do case "$a" in -misched-cluster=0) echo "unknown option" >&2; exit 1;; esac; done\nexec %s "$@"\n' "$(command -v "${CC:-cc}")" > "$W/old-cc"; chmod +x "$W/old-cc"
printf 'fn main() { println!("{}", 6 * 7); }\n' > "$W/plain.cl"
CC="$W/old-cc" CLACK_CACHE_DIR="$W/old-cache" "$CLACK" build --release -o "$W/plain" "$W/plain.cl" 2> "$W/err" || { cat "$W/err"; echo "FAIL an older clang"; exit 1; }
[ "$("$W/plain")" = 42 ] && [ ! -s "$W/err" ] || { cat "$W/err"; echo "FAIL an older clang is heard of"; exit 1; }
echo "kept builds OK"
