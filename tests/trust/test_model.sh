#!/usr/bin/env bash
# library/model: its own tests (against trying everything), the example, and the example of the README.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-model.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/library" "$tmp/examples"
cp -R "$root/library/model" "$tmp/library/model"; cp -R "$root/examples/model" "$tmp/examples/model"
cd "$tmp/library/model" && "$clack" test . | grep '7 passed; 0 failed' > /dev/null || { "$clack" test .; echo "FAIL library/model"; exit 1; }
cd "$tmp/examples/model" && "$clack" test . -- --schedules all > "$tmp/out" 2>&1 || { cat "$tmp/out"; echo "FAIL examples/model"; exit 1; }
grep -q 'clerks_at_once: [0-9]* interleavings, none failed; complete' "$tmp/out" || { cat "$tmp/out"; echo "FAIL not complete"; exit 1; }
# The code of the README, and what it says that this prints.
mkdir -p "$tmp/readme/src"
printf '[package]\nname = "readme"\nversion = "0.1.0"\n\n[dependencies]\nmodel = { path = "../library/model" }\n' > "$tmp/readme/clack.toml"
awk '/^```rust/{p=1;next} /^```/{p=0} p' "$root/library/model/README.md" > "$tmp/readme/src/main.cl"
awk '/^```$/{n++; next} n==3{print}' "$root/library/model/README.md" > "$tmp/want"
cd "$tmp/readme" && "$clack" run . | sed '/^$/d' > "$tmp/have"
diff -u "$tmp/want" "$tmp/have" || { echo "FAIL the README says something else"; exit 1; }
echo "PASS model"
