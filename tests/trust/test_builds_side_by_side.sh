#!/usr/bin/env bash
# Many builds at once share one cache: when it is empty, when it is full, and while `clack cache gc` empties it. Each program is built and runs.
set -euo pipefail
CLACK="${CLACK:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}"
W="$(mktemp -d "${TMPDIR:-/tmp}/clack-side.XXXXXX")"; jobs=(); gc=""
trap 'touch "$W/stop"; wait; rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache"
fail() { echo "FAIL $*"; exit 1; }
n=16; cd "$W"
write() {  # the round: another program each time, with the parts of the runtime that std::net and tasks need
  local i; for i in $(seq $n); do cat > "p$i.cl" <<CL
use std::net::TcpListener;
use std::thread;
fn main() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let t = thread::spawn(move || $1 * 100 + $i);
    println!("{} {}", t.join().unwrap(), l.local_addr().is_ok());
}
CL
  done
}
one() {  # number, round, the rest for clack
  local i=$1 round=$2; shift 2
  "$CLACK" build "$@" -o "o$i" "p$i.cl" > "log$i" 2>&1 && [ "$("./o$i")" = "$((round * 100 + i)) true" ] || { cat "log$i" > "bad$i"; echo "program $i" >> "bad$i"; }
}
round() {  # what it is, its number, the rest for clack
  local what=$1 i p; shift; write "$1"; jobs=()
  for i in $(seq $n); do one "$i" "$@" & jobs+=($!); done
  for p in "${jobs[@]}"; do wait "$p" || true; done
  if ls bad* > /dev/null 2>&1; then head -5 bad*; fail "$what"; fi
  echo "ok   $what"
}
export CLACK_LINKER=system  # the linker of the system reads the archives in the cache itself, last of all
round "$n builds at once, empty cache" 1
round "$n builds at once, full cache" 2
round "$n release builds at once" 3 --release
( while [ ! -e stop ]; do "$CLACK" cache gc > /dev/null 2>&1 || touch gcbad; done ) & gc=$!
round "$n builds while the cache is emptied" 4
round "$n more" 5 --release
touch stop; wait "$gc"; [ ! -e gcbad ] || fail "clack cache gc"
"$CLACK" cache gc > /dev/null
[ -z "$(find cache -type f ! -name '.clack.*' ! -name 'CACHEDIR.TAG')" ] || { find cache -type f; fail "something is left in the cache"; }
echo "ok   an emptied cache is empty"
