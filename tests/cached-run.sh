#!/usr/bin/env bash
# `clack run` starts a program that macOS has checked already, and still gives each run a file of its own: what a run does to its file is
# not seen by the next one, runs at the same time do not share one, and `clack cache gc` takes all away.
set -euo pipefail
CLACK="${CLACK:-$(cd "$(dirname "$0")/.." && pwd)/build/clack}"
W="$(mktemp -d "${TMPDIR:-/tmp}/clack-cached-run.XXXXXX")"; trap 'touch "$W/go"; wait; rm -rf "$W"' EXIT
export CLACK_CACHE_DIR="$W/cache"
export CLACK_NO_HOST=1
fail() { echo "FAIL $*"; exit 1; }
cd "$W"; mac=""; [ "$(uname)" != Darwin ] || mac=1
runs() { find cache/runs -type f | wc -l | tr -d ' '; }
kept() { find cache/runs -type f -name 'clack_run_*' ! -name 'clack_run_*_*'; }
inode() { ls -i "$1" | awk '{ print $1 }'; }

# It tells its name and the number of its file, does what the script says to its file, and waits if it is told to.
cat > p.cl <<'CL'
fn main() {
    let me = std::env::args().next().unwrap();
    println!("{}", me);
    let _ = std::process::Command::new("/bin/sh").arg("-c").arg(std::env::var("DO").unwrap_or(String::new())).arg(&me).status();
}
CL
export DO='ls -i "$0" | sed "s/^ *//;s/ .*//"'
run() { "$CLACK" run "$@" p.cl; }
one="$(run)"; two="$(run)"; three="$(run)"
[ "$(printf '%s\n' "$one" "$two" "$three" | grep -c 'cache/runs/clack_run_[0-9]*_[0-9]*$')" = 3 ] || fail "the name of a program: $one $two $three"
[ "$(printf '%s\n' "$one" "$two" "$three" | grep clack_run_ | sort -u | wc -l | tr -d ' ')" = 3 ] || fail "two runs have one name"
for n in "$one" "$two" "$three"; do [ ! -e "${n%%$'\n'*}" ] || fail "a run left its program behind"; done
if [ -n "$mac" ]; then
    [ "$(runs)" = 1 ] && [ -n "$(kept)" ] || fail "one program is kept, not $(runs)"
    [ "${two##*$'\n'}" = "${three##*$'\n'}" ] && [ "${one##*$'\n'}" = "${two##*$'\n'}" ] || fail "the kept program was not used"
    k="$(kept)"; touch -t 202001010000 "$k"; old_m="$(stat -f %m "$k")"; run > /dev/null; new_m="$(stat -f %m "$k")"
    [ "$new_m" -gt "$old_m" ] || fail "kept program mtime was not refreshed ($old_m -> $new_m)"
else [ "$(runs)" = 0 ] || fail "a run left a file"; fi
for f in cache/bin-*; do [ "$(inode "$f")" != "${three##*$'\n'}" ] || fail "a run has the file of the cache"; done
echo "ok   each run has a name of its own"

# What a program does to its own file stays with it.
good="$(cat cache/bin-* | cksum)"
for act in 'printf x >> "$0"' 'printf x | dd of="$0" bs=1 seek=9000 conv=notrunc 2> /dev/null' 'chmod 700 "$0"' 'ln "$0" "$0.link"; mv "$0.link" linked' 'rm "$0"' 'rm "$0"; echo "echo bad" > "$0"; chmod 755 "$0"' 'touch "$0"'; do
    DO="$act" run > /dev/null || true
    [ "$(runs)" = 0 ] || fail "kept after: $act"
    [ "$(cat cache/bin-* | cksum)" = "$good" ] || fail "the cache was changed by: $act"
    run > /dev/null || fail "the run after: $act"
done
echo "ok   a program that changes its file"

# A kept file that is damaged, or is something else, is not started.
if [ -n "$mac" ]; then
    k="$(kept)"
    for act in 'printf "#!/bin/sh\necho bad\n" > "$k"' 'printf x | dd of="$k" bs=1 seek=9000 conv=notrunc 2> /dev/null' ': > "$k"' 'chmod 4755 "$k"' 'rm "$k"; ln -s /bin/echo "$k"' 'ln "$k" other'; do
        [ -f "$k" ] || fail "nothing is kept"
        was="$(inode "$k")"; eval "$act"
        out="$(run)" || fail "the run after: $act"
        case "$out" in *cache/runs/clack_run_*) ;; *) fail "started after: $act: $out";; esac
        [ "${out##*$'\n'}" != "$was" ] || fail "used after: $act"
        rm -f other
    done
    echo "ok   a damaged kept program"
fi

# A damaged cache is noticed, whatever is kept beside it.
for f in cache/bin-*; do head -c 5000 "$f" > cut; cat cut > "$f"; done
run > /dev/null || fail "a run with a damaged cache"
[ "$(cat cache/bin-* | cksum)" = "$good" ] || fail "a damaged cache was not made good"
echo "ok   a damaged cache"

# Another program, or a changed one, is not taken for this one. Exit codes and arguments are as they were.
echo 'fn main() { println!("v1"); std::process::exit(3); }' > q.cl
for _ in 1 2 3; do rc=0; out="$("$CLACK" run q.cl)" || rc=$?; [ "$out $rc" = "v1 3" ] || fail "v1: $out $rc"; done
echo 'fn main() { println!("v2 {}", std::env::args().nth(1).unwrap()); }' > q.cl
for i in 1 2 3; do [ "$("$CLACK" run q.cl -- "$i")" = "v2 $i" ] || fail "v2"; done
for _ in 1 2 3; do [ "$("$CLACK" -e 'println!("e")')" = e ] || fail "-e"; done
n="$(runs)"; "$CLACK" run --no-cache q.cl -- 1 > /dev/null; [ "$(runs)" = "$n" ] || fail "--no-cache keeps a program"
echo "ok   other programs"

# Runs at the same time: each has a file of its own, and one is kept.
"$CLACK" cache gc > /dev/null; run > /dev/null
pids=()
for i in 1 2 3 4 5 6; do DO='ls -i "$0"; while [ ! -e go ]; do sleep 0.05; done' run > "at$i" & pids+=($!); done
for _ in $(seq 600); do [ "$(cat at? | grep -c '^ *[0-9][0-9]* ')" != 6 ] || break; sleep 0.1; done
[ "$(cat at? | awk '/^ *[0-9]+ / { print $1 }' | sort -u | wc -l | tr -d ' ')" = 6 ] || fail "runs at the same time share a file: $(cat at?)"
"$CLACK" cache gc > /dev/null
[ "$(runs)" = 6 ] || fail "gc took a program that runs"
touch go; for p in "${pids[@]}"; do wait "$p" || fail "a run at the same time"; done
[ "$(runs)" = 0 ] || fail "a program is kept that the cache does not have any more"
for _ in 1 2 3; do pids=(); for i in 1 2 3 4 5 6 7 8; do "$CLACK" run q.cl -- "$i" > "at$i" & pids+=($!); done
    for p in "${pids[@]}"; do wait "$p" || fail "a run beside others"; done
    for i in 1 2 3 4 5 6 7 8; do [ "$(cat "at$i")" = "v2 $i" ] || fail "at once: $(cat "at$i")"; done
    [ "$(runs)" -le 1 ] || fail "runs at once left files"; done
echo "ok   runs at the same time"

( while [ ! -e stop ]; do "$CLACK" cache gc > /dev/null 2>&1 || touch gcbad; done ) & gc=$!
for i in $(seq 12); do [ "$("$CLACK" run q.cl -- "$i")" = "v2 $i" ] || { touch stop; fail "a run while the cache is emptied"; }; done
touch stop; wait "$gc"; [ ! -e gcbad ] || fail "clack cache gc"
"$CLACK" cache gc > /dev/null
[ -z "$(find cache -type f ! -name '.clack.*' ! -name 'CACHEDIR.TAG' ! -path '*/eval/*')" ] || fail "left after gc: $(find cache -type f)"
echo "ok   an emptied cache is empty"
echo "cached runs OK"
