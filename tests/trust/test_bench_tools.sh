#!/usr/bin/env bash
# The two benchmark programs run, refuse a wrong output, and take Blood only where it is installed (BLOOD=path).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
command -v python3 > /dev/null || { echo "skip: needs python3"; exit 0; }
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp -R "$root/bench/suite" "$tmp/suite"
rm -rf "$tmp/suite/build"
suite() { python3 "$tmp/suite/run_suite.py" --clack "$clack" --langs c,clack --only fib --reps 1 --build-dir "$tmp/b" "$@"; }
suite --build-reps 1 > "$tmp/out"
grep -q "CPU time" "$tmp/out" && grep -q "Build after a one-line change" "$tmp/out" && grep -q "overflow and bounds checks on" "$tmp/out" || { cat "$tmp/out"; echo "FAIL: a table is missing"; exit 1; }
sed -i.bak 's/fib(40))/fib(39))/' "$tmp/suite/fib/main.clack"
if suite > "$tmp/out" 2>&1; then cat "$tmp/out"; echo "FAIL: a wrong output was timed"; exit 1; fi
grep -q "WRONG RESULT fib/clack" "$tmp/out" || { cat "$tmp/out"; echo "FAIL: the wrong output is not named"; exit 1; }
langs=clack; blood=()
if [ -n "${BLOOD:-}" ]; then langs=clack,blood; blood=(--blood "$BLOOD"); fi
python3 "$root/bench/suite/run_tooling.py" --clack "$clack" ${blood[@]+"${blood[@]}"} --langs $langs --lines 1000 --reps 1 --build-dir "$tmp/t" > "$tmp/out"
grep -q "test after an edit one test reaches" "$tmp/out" || { cat "$tmp/out"; echo "FAIL: a step is missing"; exit 1; }
[ -z "$(find "$tmp/b" "$tmp/t" -mindepth 1 -maxdepth 1 -type d)" ] || { find "$tmp/b" "$tmp/t" -maxdepth 1; echo "FAIL: folders were left behind"; exit 1; }
echo "PASS bench tools"
