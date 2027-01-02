#!/usr/bin/env bash
# The fast paths of the runtime: channels, `channel_recv_timeout`, tasks on the thread that starts them, `join`, `to_lower`, `read_line`,
# SHA-256 and atomics do what they did before, and are not slower. With the clack of the last release in $CLACK_LAST_RELEASE, the times
# of both are shown side by side; a time of more than twice that of before, in three attempts, is a failure.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: tasks need POSIX"; exit 0; }
here="$root/tests/trust/rt_concurrency"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-rt.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
limit() { perl -e 'alarm 600; exec @ARGV or die' "$@"; }
fail() { echo "FAIL $*"; exit 1; }

printf 'int main(void){return 0;}\n' > "$tmp/t.c"
checkers=""
for san in address,undefined thread; do
  if "${CC:-cc}" -fsanitize=$san "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=%s -g\n' "${CC:-cc}" $san > "$tmp/cc-${san%%,*}"; chmod +x "$tmp/cc-${san%%,*}"; checkers="$checkers $tmp/cc-${san%%,*}"
  fi
done

# Lines: empty ones, with \r, with a zero in them, as long as the buffer and around it, and a last one without an end.
python3 - "$tmp" <<'PY'
import hashlib, sys
lines = [b"", b"\r", b"a", b"a\r", b"a\r\r", b"x\0y", b"", "ä€🙂".encode()] + [b"z" * n for n in (1022, 1023, 1024, 1025, 2047, 2048, 2049, 9000)] + [b"q" * 1023 + b"\r", b"q" * 1024 + b"\r"]
for name, data in (("ends", b"\n".join(lines) + b"\n"), ("open", b"\n".join(lines) + b"\nlast"), ("none", b""), ("only_cr", b"\r")):
    open(f"{sys.argv[1]}/{name}.in", "wb").write(data)
    got = data.split(b"\n")
    last = got.pop()  # has no end, so a \r there belongs to it
    got = [s[:-1] if s.endswith(b"\r") else s for s in got] + ([last] if last else [])
    open(f"{sys.argv[1]}/{name}.want", "w").write("".join(f"{len(s)} {hashlib.sha256(s).hexdigest()}\n" for s in got) + f"{len(got)}\n")
# What `right.cl` says of SHA-256, from somebody else.
s, out = b"", ""
for i in range(300): out += f"sha {hashlib.sha256(s).hexdigest()}\n"; s += bytes([33 + i % 90])
open(f"{sys.argv[1]}/sha.want", "w").write(out)
PY

cat > "$tmp/catch_lock.cl" <<'CL_EOF'
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::{Mutex, RwLock};

fn main() {
    // Acquire Mutex guard outside catch_unwind, move/drop it inside catch_unwind,
    // drop the Mutex, then trigger an outer panic.
    let outer = catch_unwind(AssertUnwindSafe(|| {
        let m = Mutex::new(42i64);
        let g = m.lock().unwrap();
        let inner = catch_unwind(AssertUnwindSafe(move || {
            assert_eq!(*g, 42);
            drop(g);
        }));
        assert!(inner.is_ok());
        drop(m);
        panic!("outer panic after mutex drop");
    }));
    assert!(outer.is_err());

    // Same when inner catch_unwind also panics after dropping the moved outer guard.
    let outer2 = catch_unwind(AssertUnwindSafe(|| {
        let m = Mutex::new(99i64);
        let g = m.lock().unwrap();
        let inner = catch_unwind(AssertUnwindSafe(move || {
            assert_eq!(*g, 99);
            drop(g);
            panic!("inner panic after drop");
        }));
        assert!(inner.is_err());
        drop(m);
        panic!("outer panic 2");
    }));
    assert!(outer2.is_err());

    // Nested RwLock read guard across panicking inner catch_unwind must not drop outer tracking.
    let rw = RwLock::new(7i64);
    let r_out = rw.read().unwrap();
    let inner3 = catch_unwind(AssertUnwindSafe(|| {
        let r_in = rw.read().unwrap();
        assert_eq!(*r_in, 7);
        panic!("inner rw panic");
    }));
    assert!(inner3.is_err());
    assert_eq!(*r_out, 7);
    drop(r_out);
    let mut w = rw.write().unwrap();
    *w = 8;
    assert_eq!(*w, 8);
    println!("CATCH_LOCK_OK");
}
CL_EOF

for cc in "" release $checkers; do
  for name in right here lines; do
    case "$cc" in
      "") "$clack" build -o "$tmp/$name" "$here/$name.cl" ;;
      release) "$clack" build --release -o "$tmp/$name" "$here/$name.cl" ;;
      *) env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-${cc##*-}" "$clack" build -o "$tmp/$name" "$here/$name.cl" ;;
    esac
  done
  for name in right here; do
    limit "$tmp/$name" > "$tmp/out" 2> "$tmp/err" || { tail -5 "$tmp/err"; fail "$name.cl ${cc##*/}"; }
    diff "$here/$name.txt" "$tmp/out" || fail "$name.cl ${cc##*/}"
    if grep -Eq 'Sanitizer|runtime error' "$tmp/err"; then head -40 "$tmp/err"; fail "$name.cl ${cc##*/}"; fi
  done
  grep '^sha ' "$here/right.txt" | cmp -s - "$tmp/sha.want" || fail "SHA-256"
  for name in ends open none only_cr; do "$tmp/lines" < "$tmp/$name.in" | diff - "$tmp/$name.want" || fail "lines: $name ${cc##*/}"; done
  case "$cc" in
    "") "$clack" build -o "$tmp/catch_lock" "$tmp/catch_lock.cl" ;;
    release) "$clack" build --release -o "$tmp/catch_lock" "$tmp/catch_lock.cl" ;;
    *) env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-${cc##*-}" "$clack" build -o "$tmp/catch_lock" "$tmp/catch_lock.cl" ;;
  esac
  limit "$tmp/catch_lock" > "$tmp/out" 2> "$tmp/err" || { tail -5 "$tmp/err"; fail "catch_lock.cl ${cc##*/}"; }
  [ "$(cat "$tmp/out")" = "CATCH_LOCK_OK" ] || fail "catch_lock.cl output ${cc##*/}"
  if grep -Eq 'Sanitizer|runtime error' "$tmp/err"; then head -40 "$tmp/err"; fail "catch_lock.cl ${cc##*/}"; fi
done
echo "ok   the same results"

old="${CLACK_LAST_RELEASE:-}"
[ -n "$old" ] || { echo "ok   (set CLACK_LAST_RELEASE to compare the speed)"; exit 0; }
"$old" build --release -o "$tmp/was" "$here/speed.cl"; "$clack" build --release -o "$tmp/is" "$here/speed.cl"
python3 -c 'import sys; open(sys.argv[1], "w").write("".join("x" * (i % 120) + "\n" for i in range(400000)))' "$tmp/long.in"
for attempt in 1 2 3; do
  for which in was is; do { "$tmp/$which"; for _ in 1 2 3; do "$tmp/$which" lines < "$tmp/long.in"; done; } >> "$tmp/$which.ps"; done
  slower=$(awk '{ k = FILENAME ~ /was.ps$/ ? "a" : "b"; if (!((k, $1) in t) || $2 < t[k, $1]) t[k, $1] = $2; if (!seen[$1]++) name[++n] = $1 }
    END { for (i = 1; i <= n; i++) { a = t["a", name[i]]; b = t["b", name[i]]; printf "  %-22s %9.1f ns %9.1f ns %7.2fx\n", name[i], a / 1000, b / 1000, a / b > "/dev/stderr"; if (b > 2 * a) print name[i] } }' \
    "$tmp/was.ps" "$tmp/is.ps" 2> "$tmp/table")
  [ -n "$slower" ] || break
done
echo "  $("$old" --version) -> $("$clack" --version)"; cat "$tmp/table"
[ -z "$slower" ] || fail "slower: $slower"
echo "ok   not slower"
