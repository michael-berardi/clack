#!/bin/bash
# The trust suite's programs as Windows programs: built here for x86_64-pc-windows-gnu, run via PicoSoft by default
# (native zero-VM execution) or wine/linack/docker fallback, and compared with the lines that rustc's programs print.
# What Windows itself answers in another way is in <name>.windows.txt beside <name>.txt. What cannot apply is in SKIPPED, what PicoSoft
# does not run yet in SKIPPED.picosoft. CLACK_WIN_RUNNER=picosoft|wine picks the runner.
#   tests/windows/run.sh [part of a name]
# Needs x86_64-w64-mingw32-gcc, and picosoft (default), wine, linack, or docker.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); clack=${CLACK:-$root/build/clack}; want=${1:-}; jobs=${JOBS:-6}
work=$(mktemp -d "${TMPDIR:-/tmp}/clack-windows.XXXXXX"); work=$(cd "$work" && pwd -P); box=
ctr="${CLACK_CONTAINER_CMD:-$(command -v linack || command -v docker || true)}"
ctr_() {
  if [ "$(basename "$ctr")" = "linack" ]; then "$ctr" "$@"
  else "$ctr" ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} "$@"; fi
}
done_() { [ -z "$box" ] || ctr_ rm -f "$box" > /dev/null 2>&1 || true; rm -rf "$work"; }
trap done_ EXIT
mkdir "$work/exe"
runner="${CLACK_WIN_RUNNER:-auto}"
case "$runner" in auto|picosoft|wine) ;; *) echo "run.sh: CLACK_WIN_RUNNER must be auto, picosoft or wine, not $runner" >&2; exit 2;; esac
if [ "$runner" = "picosoft" ] && ! command -v picosoft >/dev/null 2>&1; then echo "run.sh: picosoft is not installed" >&2; exit 2; fi
if [ "$runner" = "picosoft" ] || { [ "$runner" = "auto" ] && command -v picosoft >/dev/null 2>&1; }; then
  export CLACK_WIN_RUNNER=picosoft
  inside=(python3)
elif command -v wine >/dev/null 2>&1 && wine --version >/dev/null 2>&1; then
  export CLACK_WIN_RUNNER=wine
  inside=(python3)
else
  export CLACK_WIN_RUNNER=wine
  [ -n "$ctr" ] || { echo "run.sh: no runner: install picosoft, wine, linack or docker" >&2; exit 2; }
  if [ "$(basename "$ctr")" = linack ]; then  # linack has no `image inspect` and no `-q`
    "$ctr" images | grep -q 'clack-windows-wine' || "$ctr" build --platform linux/amd64 -t clack-windows-wine "$root/tests/windows" > "$work/image.log" 2>&1 || { tail -20 "$work/image.log" >&2; exit 2; }
  else
    ctr_ image inspect clack-windows-wine > /dev/null 2>&1 || ctr_ build -q --platform linux/amd64 -t clack-windows-wine "$root/tests/windows" > /dev/null
  fi
  box=clack-windows-$$
  ctr_ run -d --rm --name "$box" --platform linux/amd64 -v "$root:$root:ro" -v "$work:$work" clack-windows-wine > /dev/null
  ctr_ exec "$box" wineserver -p
  if [ "$(basename "$ctr")" = "linack" ]; then
    inside=("$ctr" exec -e THROWN_AWAY=1 -e "UPDATE=${UPDATE:-}" "$box" python3)
  else
    inside=("$ctr" ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} exec -e THROWN_AWAY=1 -e "UPDATE=${UPDATE:-}" "$box" python3)
  fi
fi
listed() { grep -v '^#' "$root/tests/windows/$2" | grep -qE "^$1( |\$)"; }
if [ "$CLACK_WIN_RUNNER" = picosoft ] && [ -n "${UPDATE:-}" ]; then echo "run.sh: UPDATE needs CLACK_WIN_RUNNER=wine" >&2; exit 2; fi
: > "$work/left"
build() {
  local f=$1 name; name=${f#"$root"/tests/}; name=$(echo "${name#trust/}" | tr / +); name=${name%.cl}
  case "$name" in messages+*) { cat "$f"; echo 'fn said(p: String) -> String { p.strip_prefix("task panicked: ").unwrap_or("?").to_string() }'; } > "$3/$name.cl"; f=$3/$name.cl;; esac  # as in test_messages.sh
  "$2" build --target x86_64-pc-windows-gnu -o "$3/exe/$name.exe" "$f" > "$3/exe/$name.log" 2>&1 || { rm -f "$3/exe/$name.exe"; echo "FAIL $name does not build: $(head -3 "$3/exe/$name.log" | tr '\n' ' ')"; }
}
export -f build; export root
find "$root/tests/trust" "$root/tests/windows" -name '*.cl' | sort | while read -r f; do
  [ -f "${f%.cl}.txt" ] || continue
  name=${f#"$root"/tests/}; name=${name%.cl}
  case "$name" in *"$want"*) ;; *) continue;; esac
  if listed "$name" SKIPPED; then continue; fi
  if [ "$CLACK_WIN_RUNNER" = picosoft ] && [ -z "${CLACK_WIN_ALL:-}" ] && listed "$name" SKIPPED.picosoft; then echo "$name" >> "$work/left"; continue; fi
  printf '%s\0' "$f"
done | xargs -0 -P "$jobs" -I{} bash -c 'build "$@"' _ {} "$clack" "$work" | tee "$work/unbuilt"
x86_64-w64-mingw32-gcc -O1 -o "$work/tools.exe" "$root/tests/windows/tools.c"
code=0; "${inside[@]}" "$root/tests/windows/run.py" "$root" "$work/exe" "$jobs" || code=1
# UPDATE=1 writes what was printed as <name>.windows.txt: read each line of it before it is kept.
for new in "$work"/exe/*.new; do [ -f "$new" ] || continue; at=$(basename "$new" .new | tr + /); [ -f "$root/tests/trust/$at.cl" ] && cp "$new" "$root/tests/trust/$at.windows.txt" || cp "$new" "$root/tests/$at.txt"; done
[ ! -s "$work/unbuilt" ] || code=1
if [ -s "$work/left" ]; then echo "not run, PicoSoft does not run them yet (tests/windows/SKIPPED.picosoft): $(tr '\n' ' ' < "$work/left")"; fi
exit $code
