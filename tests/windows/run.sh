#!/bin/bash
# The trust suite's programs as Windows programs: built here for x86_64-pc-windows-gnu, run in wine, and compared with the lines that rustc's
# programs print. What Windows itself answers in another way is in <name>.windows.txt beside <name>.txt. What cannot apply is in SKIPPED.
#   tests/windows/run.sh [part of a name]
# Needs x86_64-w64-mingw32-gcc, and wine or docker. With docker, CLACK_DOCKER_CONTEXT names its context.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); clack=${CLACK:-$root/build/clack}; want=${1:-}; jobs=${JOBS:-6}
work=$(mktemp -d "${TMPDIR:-/tmp}/clack-windows.XXXXXX"); work=$(cd "$work" && pwd -P); box=
docker_() { docker ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} "$@"; }
done_() { [ -z "$box" ] || docker_ rm -f "$box" > /dev/null 2>&1 || true; rm -rf "$work"; }
trap done_ EXIT
mkdir "$work/exe"
if command -v wine > /dev/null && wine --version > /dev/null 2>&1; then inside=(python3)
else
  docker_ image inspect clack-windows-wine > /dev/null 2>&1 || docker_ build -q --platform linux/amd64 -t clack-windows-wine "$root/tests/windows" > /dev/null
  box=clack-windows-$$
  docker_ run -d --rm --name "$box" --platform linux/amd64 -v "$root:$root:ro" -v "$work:$work" clack-windows-wine > /dev/null
  docker_ exec "$box" wineserver -p
  inside=(docker ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} exec -e THROWN_AWAY=1 -e "UPDATE=${UPDATE:-}" "$box" python3)
fi
skipped() { grep -v '^#' "$root/tests/windows/SKIPPED" | grep -qE "^$1( |\$)"; }
build() {
  local f=$1 name; name=$(echo "${f#"$root"/tests/trust/}" | tr / + ); name=${name%.cl}
  case "$name" in messages+*) { cat "$f"; echo 'fn said(p: String) -> String { p.strip_prefix("task panicked: ").unwrap_or("?").to_string() }'; } > "$3/$name.cl"; f=$3/$name.cl;; esac  # as in test_messages.sh
  "$2" build --target x86_64-pc-windows-gnu -o "$3/exe/$name.exe" "$f" > "$3/exe/$name.log" 2>&1 || { rm -f "$3/exe/$name.exe"; echo "FAIL $name does not build: $(head -3 "$3/exe/$name.log" | tr '\n' ' ')"; }
}
export -f build; export root
find "$root/tests/trust" "$root/tests/windows" -name '*.cl' | sort | while read -r f; do
  [ -f "${f%.cl}.txt" ] || continue
  name=${f#"$root"/tests/}; name=${name%.cl}
  case "$name" in *"$want"*) ;; *) continue;; esac
  skipped "$name" || printf '%s\0' "$f"
done | xargs -0 -P "$jobs" -I{} bash -c 'build "$@"' _ {} "$clack" "$work" | tee "$work/unbuilt"
x86_64-w64-mingw32-gcc -O1 -o "$work/tools.exe" "$root/tests/windows/tools.c"
code=0; "${inside[@]}" "$root/tests/windows/run.py" "$root" "$work/exe" "$jobs" || code=1
# UPDATE=1 writes what was printed as <name>.windows.txt: read each line of it before it is kept.
for new in "$work"/exe/*.new; do [ -f "$new" ] || continue; at=$(basename "$new" .new | tr + /); [ -f "$root/tests/trust/$at.cl" ] && cp "$new" "$root/tests/trust/$at.windows.txt" || cp "$new" "$root/tests/windows/$(basename "$at").txt"; done
[ ! -s "$work/unbuilt" ] || code=1
exit $code
