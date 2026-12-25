#!/usr/bin/env bash
# The parts of the runtime that manage memory by themselves, against a plain model of what they do: Json, Map and the small blocks.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cc=${CC:-cc}; flags="-std=c11 -g -Wall -Wextra -Werror -Wno-unused-parameter -I$root/runtime"
printf 'int main(void){return 0;}\n' > "$tmp/t.c"; san=
"$cc" -fsanitize=address,undefined "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null && san=1
for t in json map blocks; do
  $cc $flags -O2 "$root/tests/trust/runtime_c/$t.c" "$root/runtime/clack_rt.c" -lm -lpthread -o "$tmp/$t"
  [ "$("$tmp/$t")" = ok ] || { echo "FAIL $t"; exit 1; }
  if [ -n "$san" ]; then
    $cc $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined "$root/tests/trust/runtime_c/$t.c" "$root/runtime/clack_rt.c" -lm -lpthread -o "$tmp/$t.san"
    [ "$("$tmp/$t.san")" = ok ] || { echo "FAIL $t with sanitizers"; exit 1; }
  fi
  echo "ok   $t"
done
for few in 0 1 7 40 300; do  # objects whose names have no number, as in a text with more than 16 million different ones
  $cc $flags -DJSON_NAMES=$few ${san:+-fsanitize=address,undefined -fno-sanitize-recover=undefined} -O1 "$root/tests/trust/runtime_c/json.c" "$root/runtime/clack_rt.c" -lm -lpthread -o "$tmp/few"
  [ "$("$tmp/few")" = ok ] || { echo "FAIL json with $few numbered names"; exit 1; }
done
echo "ok   json with few numbered names"

# Decimals: the runtime is part of the program, for its insides are looked at
$cc $flags -Wno-misleading-indentation -Wno-uninitialized -O2 "$root/tests/trust/runtime_c/numbers.c" -lm -lpthread -o "$tmp/numbers"
"$tmp/numbers" || { echo "FAIL numbers"; exit 1; }
"$tmp/numbers" powers > "$tmp/powers"
python3 -I - "$tmp/powers" <<'PY' || { echo "FAIL powers of ten"; exit 1; }
import sys
n = 0
for line in open(sys.argv[1]):
    k, bits = line.split(); k = int(k); n += 1
    a, b = (10 ** k, 1) if k >= 0 else (1, 10 ** -k)   # a / b, of which the first 128 bits are to be found
    shift = 128 - a.bit_length() + b.bit_length()
    x = (a << shift) // b if shift >= 0 else a // (b << -shift)
    while x >> 128: shift -= 1; x = (a << shift) // b if shift >= 0 else a // (b << -shift)
    while not x >> 127: shift += 1; x = (a << shift) // b if shift >= 0 else a // (b << -shift)
    assert x == int(bits, 16), k
assert n == 667
PY
echo "ok   numbers"
# What Clack allocated is not malloc's: the C that the compiler writes gives it back to clack_free.
if grep -nE 'line\(g,"([^"]*[^_a-z"])?free\(' "$root"/compiler/*.[ch]; then echo "FAIL the compiler writes free()"; exit 1; fi
for f in "$root"/runtime/clack_*.c; do  # and so does the runtime, where the name is given another meaning
  case "$f" in */clack_wasm.c) continue;; esac
  ! grep -qE '(^|[^_a-z])free\(' "$f" || grep -q '^#define free(p) clack_free(p)' "$f" || { echo "FAIL $f calls free()"; exit 1; }
done
echo "ok   no free() in what is written"
