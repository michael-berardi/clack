#!/bin/bash
# Runs a Windows program: defaults to PicoSoft (native zero-VM runner), else local wine,
# or the container that CLACK_WINE_CONTAINER names (via linack or docker).
# As CLACK_RUNNER it lets `clack run` and `clack test --target x86_64-pc-windows-gnu` start what they build.
set -u
if [ "${CLACK_WIN_RUNNER:-auto}" != "wine" ] && [ -z "${CLACK_WINE_CONTAINER:-}" ] && command -v picosoft >/dev/null 2>&1; then
  exec picosoft run "$@"
fi
if [ -z "${CLACK_WINE_CONTAINER:-}" ]; then exec wine "$@"; fi
CTR="${CLACK_CONTAINER_CMD:-$(command -v linack || command -v docker)}"
pass=(); while IFS='=' read -r name _; do case "$name" in CLACK_*|WINE_*) pass+=(-e "$name");; esac; done < <(env)
if [ "$(basename "$CTR")" = "linack" ]; then
  exec "$CTR" exec -i -w "$PWD" ${pass[@]+"${pass[@]}"} "$CLACK_WINE_CONTAINER" wine "$@"
fi
exec "$CTR" ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} exec -i -w "$PWD" ${pass[@]+"${pass[@]}"} "$CLACK_WINE_CONTAINER" wine "$@"
