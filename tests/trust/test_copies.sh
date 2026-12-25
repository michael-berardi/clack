#!/usr/bin/env bash
# Who has which value. copies.cl has every case that once went wrong; gen_copies.py makes programs and works out what they print.
# More of them: `gen_copies.py build/clack --programs 5000`.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-copies.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
asan=""
if "${CC:-cc}" -fsanitize=address,undefined "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  asan="$tmp/cc"; printf '#!/bin/sh\nexec %s "$@" -fsanitize=address,undefined -fno-sanitize=pointer-overflow,nonnull-attribute -g\n' "${CC:-cc}" > "$asan"; chmod +x "$asan"
fi
for name in copies kept_parts kept_parts_of kept_parts_inside json_parts map_entries lent_beside_json; do for how in "" --release; do for cc in "" "$asan"; do
  env ${cc:+CC="$cc"} "$clack" build --no-cache $how -o "$tmp/a" "$root/tests/trust/$name.cl"
  "$tmp/a" > "$tmp/out" 2>&1 && diff "$root/tests/trust/$name.txt" "$tmp/out" || { echo "FAIL $name.cl $how ${cc:+(checked for memory)}"; exit 1; }
done; done; echo "ok   $name.cl"; done
printf 'fn main() { let a = std::Json::object(); a.set("k", "text"); }\n' > "$tmp/j.cl"
! "$clack" build -o "$tmp/j" "$tmp/j.cl" > "$tmp/log" 2>&1 && grep -q "takes a Json here, found String" "$tmp/log" || { echo "FAIL text put into a Json"; exit 1; }
python3 "$root/tests/trust/gen_copies.py" "$clack" --programs "${CLACK_PROGRAMS:-60}" --seed 100000
python3 "$root/tests/trust/gen_json.py" "$clack" --programs "${CLACK_PROGRAMS:-60}" --seed 100000
if [ -n "$asan" ]; then for gen in copies json; do python3 "$root/tests/trust/gen_$gen.py" "$clack" --programs 20 --seed 200000 --asan "$asan"; done; fi
printf 'fn main() { if true { break; } }\n' > "$tmp/b.cl"
! "$clack" check "$tmp/b.cl" > "$tmp/log" 2>&1 && grep -q CL3013 "$tmp/log" || { echo "FAIL break outside a loop"; exit 1; }
printf 'fn main() {\n    let s = "abc".to_string(); let i = 5;\n    println!("{}", &s[i..2]);\n}\n' > "$tmp/s.cl"
"$clack" run "$tmp/s.cl" > "$tmp/log" 2>&1 && exit 1; grep -q "s.cl:3: panic: slice out of bounds" "$tmp/log" || { echo "FAIL place of a slice"; cat "$tmp/log"; exit 1; }
echo "copies OK"
