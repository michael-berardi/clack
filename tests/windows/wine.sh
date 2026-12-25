#!/bin/bash
# Runs a Windows program: with the wine of this machine, or in the container that CLACK_WINE_CONTAINER names (tests/windows/run.sh starts one).
# As CLACK_RUNNER it lets `clack run` and `clack test --target x86_64-pc-windows-gnu` start what they build.
set -u
if [ -z "${CLACK_WINE_CONTAINER:-}" ]; then exec wine "$@"; fi
pass=(); while IFS='=' read -r name _; do case "$name" in CLACK_*|WINE_*) pass+=(-e "$name");; esac; done < <(env)
exec docker ${CLACK_DOCKER_CONTEXT:+--context "$CLACK_DOCKER_CONTEXT"} exec -i -w "$PWD" ${pass[@]+"${pass[@]}"} "$CLACK_WINE_CONTAINER" wine "$@"
