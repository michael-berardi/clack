#!/usr/bin/env bash
# std::http::send: what it sends, what it reports, its limits, and stopping it. Everything is local.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: needs POSIX"; exit 0; }
echo '#include <curl/curl.h>' | "${CC:-cc}" -E -x c - >/dev/null 2>&1 || { echo "skip: no libcurl headers"; exit 0; }
command -v openssl >/dev/null || { echo "skip: no openssl to make a certificate"; exit 0; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-http.XXXXXX"); server=""
trap '[ -z "$server" ] || { kill "$server" 2>/dev/null; wait "$server" 2>/dev/null || true; }; rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:secp384r1 -nodes -days 1 -subj /CN=127.0.0.1 -addext subjectAltName=IP:127.0.0.1 -keyout "$tmp/key" -out "$tmp/cert" 2>/dev/null
python3 "$root/tests/trust/http_server.py" "$tmp/cert" "$tmp/key" > "$tmp/ports" & server=$!
for _ in $(seq 100); do [ -s "$tmp/ports" ] && break; sleep 0.1; done
read -r port tls < "$tmp/ports"
asan=""
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
if "${CC:-cc}" -fsanitize=address "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  asan="$tmp/cc"; printf '#!/bin/sh\nexec %s "$@" -fsanitize=address -g\n' "${CC:-cc}" > "$asan"; chmod +x "$asan"
fi
for cc in "" $asan; do
  rm -rf "$tmp/run"; mkdir "$tmp/run"
  if [ -z "$cc" ]; then "$clack" build -o "$tmp/a" "$root/tests/trust/http_send.cl"
  else env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-asan" "$clack" build -o "$tmp/a" "$root/tests/trust/http_send.cl"; fi
  # a proxy from the environment would hide what is tested
  env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY no_proxy=127.0.0.1,localhost \
    perl -e 'alarm 900; exec @ARGV or die' "$tmp/a" "$port" "$tls" "$tmp/run" > "$tmp/out" 2>"$tmp/err" &&
    diff "$root/tests/trust/http_send.txt" "$tmp/out" && ! grep -q Sanitizer "$tmp/err" || { echo "FAIL http_send.cl ${cc:+(checked for memory)}"; cat "$tmp/out"; head -40 "$tmp/err"; exit 1; }
  [ "$(ls -A "$tmp/run")" = got ] || { echo "FAIL left behind: $(ls -A "$tmp/run")"; exit 1; }
done
echo "ok   http_send.cl"
