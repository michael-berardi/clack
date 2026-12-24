#!/usr/bin/env bash
# A `&str` that is cut out of a text is a part of it: nothing is copied, and what it is cut from stays as it is and where it is for as long
# as the part is used. The text files hold what rustc's build of these programs prints; every program also runs under the memory
# checker. What is in `refused` is refused by rustc too; the first line says with which error it is here.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=$PWD/build/clack; DIR=$PWD/tests/trust/text_views; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
printf '#!/bin/sh\nexec cc -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer "$@"\n' > "$WORK/checked"; chmod +x "$WORK/checked"
echo 'int main(void) { return 0; }' > "$WORK/t.c"; checked=; if "$WORK/checked" "$WORK/t.c" -o "$WORK/t" 2>/dev/null && "$WORK/t"; then checked=1; fi
run() {  # what it is called, the program, what it prints
  "$WORK/p" > "$WORK/out" 2> "$WORK/err" || { head -20 "$WORK/err"; echo "FAIL $1"; exit 1; }
  diff "$WORK/out" "$2" || { echo "FAIL $1"; exit 1; }
}
for f in "$DIR"/*.cl; do
  for mode in "" --release; do "$CLACK" build $mode -o "$WORK/p" "$f" > "$WORK/log" 2>&1 || { cat "$WORK/log"; echo "FAIL $f $mode"; exit 1; }; run "$f $mode" "${f%.cl}.txt"; done
  if [ -n "$checked" ]; then CC="$WORK/checked" "$CLACK" build --no-cache -o "$WORK/p" "$f" > /dev/null; run "$f, checked" "${f%.cl}.txt"; fi
  echo "ok   $(basename "$f" .cl)"
done
for f in "$DIR"/refused/*.cl; do
  want=$(head -1 "$f" | cut -c4-)
  if "$CLACK" build -o "$WORK/p" "$f" > "$WORK/out" 2>&1; then echo "FAIL accepted: $f"; exit 1; fi
  grep -q "error\[$want\]" "$WORK/out" || { cat "$WORK/out"; echo "FAIL not $want: $f"; exit 1; }
done
echo "ok   a part that outlives its text, and a text that is changed under a part, are refused"
# No bytes are copied on the way: the C of this program makes one text, the one in `main`.
cat > "$WORK/cut.cl" <<'P'
fn cut(s: &str) -> Option<&str> { let (k, v) = s.split_once('=')?; if k.trim().is_empty() { None } else { Some(&v.trim()[1..]) } }
fn main() { let s = String::from("a = bcd"); let mut n = 0; for w in s.split(' ') { n += w.len(); } println!("{:?} {}", cut(&s), n); }
P
printf '#!/bin/sh\nfor a in "$@"; do case "$a" in *.c) cat "$a" >> "%s/all.c";; esac; done\nexec cc "$@"\n' "$WORK" > "$WORK/keep"; chmod +x "$WORK/keep"
CC="$WORK/keep" "$CLACK" build --no-cache -o "$WORK/p" "$WORK/cut.cl" > /dev/null
[ "$("$WORK/p")" = 'Some("cd") 5' ] || { echo "FAIL what the parts say"; exit 1; }
sed -n '/^[^ ].*clack_user_cut(.*{/,/^}/p' "$WORK/all.c" > "$WORK/cut.c"; [ -s "$WORK/cut.c" ] || { echo "FAIL no C of cut"; exit 1; }
if grep -n 'clack_str_clone\|clack_str_slice\|clack_str_trim(' "$WORK/cut.c"; then echo "FAIL a part was copied"; exit 1; fi
echo "ok   nothing is copied"
