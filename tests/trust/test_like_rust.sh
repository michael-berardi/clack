#!/usr/bin/env bash
# Programs that mean the same in Rust: the text files hold what rustc's build of them prints, where rustc takes them. What is in
# `refused` was once accepted and did something else than it says.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=$PWD/build/clack; DIR=$PWD/tests/trust/like_rust; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
one() { # a program, in a folder of its own: built both ways, it prints what the text file holds
  local f=$1 mode w; w=$(mktemp -d "$WORK/one.XXXXXX")
  for mode in "" --release; do
    "$CLACK" build $mode -o "$w/p" "$f" > "$w/log" 2>&1 || { cat "$w/log"; echo "FAIL $f $mode does not build"; return 1; }
    "$w/p" > "$w/out" 2> "$w/err" || { cat "$w/err"; echo "FAIL $f $mode"; return 1; }
    diff "$w/out" "${f%.cl}.txt" || { echo "FAIL $f $mode"; return 1; }
  done
  rm -rf "$w"
}
export -f one; export CLACK WORK
printf '%s\0' "$DIR"/*.cl | xargs -0 -n 1 -P "${JOBS:-4}" bash -c 'one "$1"' _
if command -v leaks > /dev/null; then for n in boxes_are_shown boxes_in_closures shared_one_pointer option_of_a_text texts_out_of_written_calls; do
  "$CLACK" build -o "$WORK/p" "$DIR/$n.cl"; leaks --atExit -- "$WORK/p" > "$WORK/out" 2>&1 || true
  grep -q ' 0 leaks for 0 total leaked bytes' "$WORK/out" || { grep 'leaks\{0,1\} for' "$WORK/out"; echo "FAIL $n leaks"; exit 1; }
done; fi
for f in "$DIR"/refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$CLACK" build -o "$WORK/p" "$f" > "$WORK/out" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$WORK/out" || { cat "$WORK/out"; echo "FAIL not $want: $f"; exit 1; }
done
printf 'fn k(n: i64) -> i64 { if n > 3 { todo!("later {n}") } if n > 1 { unreachable!() } n }\nfn main() { println!("{}", k(4)); }\n' > "$WORK/t.cl"
if "$CLACK" run "$WORK/t.cl" 2> "$WORK/err"; then echo "FAIL todo! went on"; exit 1; fi
grep -q "not yet implemented: later 4" "$WORK/err"
# `program | head -2`: SIGPIPE is ignored, as in Rust, but what `println!` has nobody to give to still ends the program.
printf 'fn main() { let mut i = 0; loop { println!("{i}"); i += 1; } }\n' > "$WORK/l.cl"
"$CLACK" build -o "$WORK/l" "$WORK/l.cl"
[ "$( (timeout 20 "$WORK/l" || true) | head -2 | tr '\n' ' ')" = "0 1 " ] || { echo "FAIL a program goes on when nobody reads"; exit 1; }
# .. unless the program has a handler of its own for the signal.
cat > "$WORK/h.cl" <<'EOF'
#[axiom] extern "C" { #[link_name("signal")] fn signal(which: i32, to: fn(i32)) -> usize; }
fn nothing(_: i32) {}
fn main() {
    unsafe { signal(13, nothing); }
    for i in 0..100000 { println!("{i}"); }
    std::fs::write(std::env::args().nth(1).unwrap(), "went on").unwrap();
}
EOF
"$CLACK" build -o "$WORK/h" "$WORK/h.cl"
{ timeout 20 "$WORK/h" "$WORK/went" || true; } | head -1 > /dev/null
[ "$(cat "$WORK/went" 2> /dev/null)" = "went on" ] || { echo "FAIL a handler of its own for SIGPIPE"; exit 1; }
# A constant of 2^63 or more is not a number below zero to the prover.
for promise in 'fn f(x: u64) -> u64 ensures { result < 10 } { M }' 'fn f(x: u64) -> u64 { prove! { M < 1 } x }' 'fn f(x: u64) -> u64 ensures { 18446744073709551615u64 < 5 } { x }'; do
  printf 'const M: u64 = 18446744073709551615;\n%s\nfn main() { println!("{}", f(1)); }\n' "$promise" > "$WORK/v.cl"
  if "$CLACK" verify --strict "$WORK/v.cl" > "$WORK/out" 2>&1; then cat "$WORK/out"; echo "FAIL proved: $promise"; exit 1; fi
  if grep -q "[1-9][0-9]* proved, 0 runtime checked, 0 unproved" "$WORK/out"; then cat "$WORK/out"; echo "FAIL proved: $promise"; exit 1; fi
done
echo "ok   text, structs, items in functions and lent lists are as in Rust"
