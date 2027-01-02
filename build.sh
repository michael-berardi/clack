#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$ROOT/build"

CC="${CC:-cc}"
CFLAGS="${CFLAGS:--O2 -std=c11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -pthread}"
LDFLAGS="${LDFLAGS:--lm -pthread}"

SRCS=(common diag lexer slice macro parser closures sema generic mir verify codegen_c cas testcache benchrun fix driver macho elf embed package fetch wasm jsonrpc lsp_tree lsp_names lsp_look lsp_ask lsp main)
RUNTIME=(rt sim http net thread gpu ml std check)

# A cross compiler for Windows (CC=x86_64-w64-mingw32-gcc) makes clack.exe.
AR="${AR:-ar}"; EXE=""; SYSTEM=$(uname -s)
case "$("$CC" -dumpmachine 2>/dev/null)" in *mingw*|*windows*) EXE=.exe; SYSTEM=Windows; [ "$AR" != ar ] || AR="${CC%gcc}ar"; LDFLAGS="-static $LDFLAGS";; esac

echo "[clack] building stage-0 compiler with $CC..."
t0=$(python3 -c 'import time; print(int(time.time()*1000))' 2>/dev/null || echo 0)
OBJ="$ROOT/build/obj"
rm -rf "$OBJ"; mkdir -p "$OBJ/runtime"
trap 'rm -rf "$OBJ"' EXIT

# Waits for what runs at the same time, and fails if one of them did.
pids=()
finish() { local bad=0 p; for p in "${pids[@]}"; do wait "$p" || bad=1; done; pids=(); return $bad; }

# The runtime, ready to link: the compiler carries it, so that a first build does not have to compile it.
RTFLAGS=(-std=c11 -O3 -ffp-contract=off -ffunction-sections -fdata-sections -fPIC "-ffile-prefix-map=$ROOT/runtime=runtime")
[ "$SYSTEM" = Darwin ] && RTFLAGS+=(-mmacosx-version-min=11.0)
# Without this the runtime needs a helper of the C compiler's own library, which the built-in linker does not have.
RTCORE=()
if [ "$(uname -sm)" = "Linux aarch64" ] && "$CC" -mno-outline-atomics -x c -c /dev/null -o "$OBJ/none.o" 2>/dev/null; then RTCORE=(-mno-outline-atomics); fi
rm -f "$OBJ/none.o"
cp "$ROOT"/runtime/clack_* "$OBJ/runtime/"
# The HTTP part needs the headers of libcurl, which Linux keeps in a package of its own. Without them it is left out of the
# compiler, and compiled when a program uses it: only such a program needs them, not Clack.
READY=("${RUNTIME[@]}")
if [ "$SYSTEM" != Windows ] && ! echo '#include <curl/curl.h>' | "$CC" -E -x c - >/dev/null 2>&1; then
  READY=(rt sim net thread gpu ml std check); : > "$OBJ/runtime/clack_http.o"; : > "$OBJ/runtime/libclack_http.a"
fi
for r in "${READY[@]}"; do
  rsmall=(); case "$r" in gpu|http|check) rsmall=(-Os);; esac
  "$CC" "${RTFLAGS[@]}" ${RTCORE[@]+"${RTCORE[@]}"} ${rsmall[@]+"${rsmall[@]}"} -pthread -c "$ROOT/runtime/clack_$r.c" -o "$OBJ/runtime/clack_$r.o" & pids+=($!)
done
# The part of the standard library that is written in Clack, as text in the compiler.
for t in std methods; do sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/^/"/' -e 's/$/\\n",/' "$ROOT/runtime/clack_$t.cl" > "$OBJ/${t}_library.h"; done
for s in "${SRCS[@]}"; do
  [ "$s" = embed ] && continue
  # What waits for the network, a disk or another program gains nothing from being fast, so it is kept small.
  small=(); case "$s" in diag|driver|cas|testcache|main|macho|elf|verify|macro|slice|closures|common|package|fetch|benchrun|fix|wasm|jsonrpc|lsp|lsp_ask|lsp_look|lsp_names|lsp_tree) small=(-Os);; esac
  "$CC" $CFLAGS ${small[@]+"${small[@]}"} -DCLACK_ROOT_DIR="\"$ROOT\"" -I"$ROOT/compiler" -I"$ROOT/runtime" -I"$OBJ" -c "$ROOT/compiler/$s.c" -o "$OBJ/$s.o" & pids+=($!)
done
finish
[ "$SYSTEM" = Darwin ] || for r in "${READY[@]}"; do "$AR" rcs "$OBJ/runtime/libclack_$r.a" "$OBJ/runtime/clack_$r.o"; done
"$CC" $CFLAGS -DCLACK_EMBED="\"$OBJ/runtime\"" -I"$ROOT/compiler" -c "$ROOT/compiler/embed.c" -o "$OBJ/embed.o"
if [ "$SYSTEM" = Windows ]; then "${WINDRES:-${CC%gcc}windres}" -I "$ROOT/compiler" "$ROOT/compiler/clack.rc" -o "$OBJ/manifest.o"; fi
"$CC" $CFLAGS "$OBJ"/*.o -o "$ROOT/build/clack$EXE" $LDFLAGS
t1=$(python3 -c 'import time; print(int(time.time()*1000))' 2>/dev/null || echo 0)
if [ "$t0" != "0" ] && [ "$t1" != "0" ]; then
  echo "[clack] built $ROOT/build/clack$EXE in $((t1 - t0)) ms ($(wc -c < "$ROOT/build/clack$EXE" | tr -d ' ') bytes)"
else
  echo "[clack] built $ROOT/build/clack$EXE"
fi
