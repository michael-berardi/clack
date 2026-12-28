#!/usr/bin/env bash
# Simulated tests: `#[test(simulated)]` and `#[tokio::test(start_paused = true)]` under runtime/clack_sim.c.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
here="$root/tests/trust/simulated"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-sim.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/*.cl "$tmp"
cd "$tmp"
bad=0
fail() { echo "FAIL: $1"; bad=1; }
# How long a test took, the seed in a token and where the runtime was built are not the same everywhere.
plain() { sed -E -e 's#(runtime/clack_[a-z]+\.c):[0-9]+#\1#' -e 's/ \([0-9]+ ns\)//' -e 's/cs1-[0-9a-f]+-/cs1-S-/' -e "s#[^ ]*/clack-sim\.[A-Za-z0-9]*/##g" -e '/^stack backtrace/d' -e '/^[0-9]+ .*0x[0-9a-f]+/d' -e '/^.*\[0x[0-9a-f]+\]$/d'; }
same() {  # name, file, arguments
    local name=$1 file=$2; shift 2
    "$clack" test "$file" -- "$@" > out 2>&1 || true
    plain < out > "$name.now"
    if [ "${UPDATE:-}" = 1 ]; then cp "$name.now" "$here/$name.txt"; return; fi
    diff -u "$here/$name.txt" "$name.now" || fail "$name is not what it was"
}
same races races.cl
same races_300 races.cl --schedules 300
same races_all races.cl --schedules all
same whole whole.cl
same whole_300 whole.cl --schedules 300
same clock clock.cl
same seen_all seen.cl --schedules all --nocapture
same small_all small.cl --skip t_chan --schedules all

# The token repeats the failure, on its own.
token=$("$clack" test races.cl -- counts --schedules 300 2>&1 | sed -n 's/.*--replay //p' | head -1 || true)
[ -n "$token" ] || fail "no token"
"$clack" test races.cl -- --replay "$token" > out 2>&1 && fail "the token does not fail"
grep -q 'simulated test `counts`: a panic at races.cl:22' out || { cat out; fail "the token does something else"; }

# The same seed gives the same run, and two seeds not always.
for i in 1 2; do "$clack" test clock.cl -- same --seed 7 --nocapture 2>&1 | grep '^\[' > "seed.$i" || true; done
[ -s seed.1 ] || fail "nothing printed"
cmp seed.1 seed.2 || fail "one seed, two runs"
for i in 1 2 3 4 5 6 7 8; do "$clack" test clock.cl -- same --seed $i --nocapture 2>&1 | grep '^\[' || true; done | sort -u | wc -l > many
[ "$(cat many)" -gt 3 ] || fail "every seed gives the same run"

# Leaving out what makes no difference leaves out no result: against the search that leaves out nothing.
for t in t_try t_timed t_late t_stop t_arc; do
    rm -f less full
    CLACK_SIM_OUT=$tmp/less "$clack" test small.cl -- $t --exact --schedules all --preemptions any > /dev/null 2>&1 || true
    CLACK_SIM_NAIVE=1 CLACK_SIM_OUT=$tmp/full "$clack" test small.cl -- $t --exact --schedules all --preemptions 2 --limit 3000 > /dev/null 2>&1 || true
    sort -u less > less.u; sort -u full > full.u
    [ -s less.u ] || fail "$t printed nothing"
    [ -z "$(comm -13 less.u full.u)" ] || { comm -13 less.u full.u; fail "$t: the reduced search misses this"; }
done

# What fails once and goes well when it is run again is not called a run that did not panic.
printf 'fn main() {}\n#[test(simulated)]\nfn left() { if !std::path::Path::new("left.txt").exists() { std::fs::write("left.txt", "x").unwrap(); panic!("not there"); } }\n' > left.cl
"$clack" test left.cl -- --schedules 9 > out 2>&1 && fail "a failure that is not repeated went by"
grep -q 'interleaving 1 of 9: a panic at left.cl:3, and the same interleaving went well when it was run again. It uses real files' out || { cat out; fail "not why it is not repeated"; }

# A program without such tests has nothing of it, and says so when asked.
printf 'fn main() {}\n#[test]\nfn one() { assert_eq!(1, 1); }\n' > plain.cl
"$clack" test plain.cl -- --schedules 5 > out 2>&1 && fail "--schedules without simulated tests"
grep -q 'is for tests marked #\[test(simulated)\]' out || { cat out; fail "no reason given"; }
"$clack" build races.cl -o races > /dev/null 2>&1 || true
! nm races | grep -q clack_sim || fail "the simulator is in a program that is not a test"
printf '#[test(simulated, fils)]\nfn a() {}\nfn main() {}\n' > wrong.cl
"$clack" test wrong.cl > out 2>&1 && fail "an unknown word was taken"
grep -q '`files`, `faults` and `schedules = N`' out || { cat out; fail "an unknown word is not explained"; }
[ $bad = 0 ] && echo "PASS simulated tests"
exit $bad
