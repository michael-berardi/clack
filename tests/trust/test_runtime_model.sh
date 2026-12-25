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
