#!/usr/bin/env bash
# A test program takes the arguments of a Rust test program: names, --exact, --skip, --ignored, --list and --nocapture.
set -euo pipefail
cd "$(dirname "$0")/../.."
C="$PWD/build/clack"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cp -R tests/trust/test_arguments "$T/w"; cd "$T/w"
is() {  # status, lines without times, arguments
    local want=$1 said=$2 got=0; shift 2
    "$C" test . -- "$@" > "$T/out" 2> "$T/err" || got=$?
    local out; out=$(sed -E 's/ \([0-9]+ ns\)$//' "$T/out" | tr '\n' ';')
    [ "$got" = "$want" ] && [ "$out" = "$said" ] || { echo "FAIL $*: $got $out"; cat "$T/err"; exit 1; }
}
is 0 'PASS iso::tests::probe;PASS iso::tests::again;PASS top;IGNORED slow;PASS boom;4 passed; 0 failed; 1 ignored;'
is 0 'PASS iso::tests::probe;PASS iso::tests::again;2 passed; 0 failed;' iso
is 0 'PASS top;1 passed; 0 failed;' --exact top
is 0 '0 passed; 0 failed;' --exact to
is 0 'PASS top;IGNORED slow;1 passed; 0 failed; 1 ignored;' --skip iso --skip=boom --test-threads=1
is 0 'PASS slow;1 passed; 0 failed;' --ignored
is 0 'slow: test;' --list slow
is 0 'probe out;' --exact iso::tests::probe --nocapture
P=1 is 78 'probe out;' --exact iso::tests::probe --nocapture
is 2 '' --bad
grep -q 'no option --bad' "$T/err"
echo "test arguments: ok"
