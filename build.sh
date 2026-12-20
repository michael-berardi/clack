#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$ROOT/build"

CC="${CC:-cc}"
CFLAGS="${CFLAGS:--O2 -std=c11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -pthread}"
LDFLAGS="${LDFLAGS:--lm -pthread}"

SRCS=(
  "$ROOT/compiler/common.c"
  "$ROOT/compiler/diag.c"
  "$ROOT/compiler/lexer.c"
  "$ROOT/compiler/parser.c"
  "$ROOT/compiler/sema.c"
  "$ROOT/compiler/mir.c"
  "$ROOT/compiler/verify.c"
  "$ROOT/compiler/codegen_c.c"
  "$ROOT/compiler/cas.c"
  "$ROOT/compiler/driver.c"
  "$ROOT/compiler/main.c"
)

echo "[clack] building stage-0 compiler with $CC..."
t0=$(python3 -c 'import time; print(int(time.time()*1000))' 2>/dev/null || echo 0)
"$CC" $CFLAGS -DCLACK_ROOT_DIR="\"$ROOT\"" -I"$ROOT/compiler" -I"$ROOT/runtime" \
  "${SRCS[@]}" -o "$ROOT/build/clack" $LDFLAGS
t1=$(python3 -c 'import time; print(int(time.time()*1000))' 2>/dev/null || echo 0)
if [ "$t0" != "0" ] && [ "$t1" != "0" ]; then
  echo "[clack] built $ROOT/build/clack in $((t1 - t0)) ms ($(wc -c < "$ROOT/build/clack" | tr -d ' ') bytes)"
else
  echo "[clack] built $ROOT/build/clack"
fi
