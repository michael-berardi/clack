#!/usr/bin/env bash
# Clack builds on a machine without the headers of libcurl, and what it builds there still runs. Only programs that use HTTP need them.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-nocurl.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
real=${CC:-cc}
mkdir "$tmp/src"; cp -R "$root/build.sh" "$root/compiler" "$root/runtime" "$tmp/src/"
# A C compiler for which <curl/curl.h> does not exist.
cat > "$tmp/cc" <<CC
#!/bin/sh
case "\$*" in *clack_http.c*) echo "curl/curl.h: No such file or directory" >&2; exit 1 ;; esac
[ "\$*" = "-E -x c -" ] && ! grep -q curl && exec $real "\$@" </dev/null
[ "\$*" = "-E -x c -" ] && exit 1
exec $real "\$@"
CC
chmod +x "$tmp/cc"
CC="$tmp/cc" bash "$tmp/src/build.sh" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
clack="$tmp/src/build/clack"
printf 'fn main() { println!("%%s", "plain"); }\n' | sed 's/%s/{}/' > "$tmp/plain.cl"
CC="$tmp/cc" "$clack" build -o "$tmp/plain" "$tmp/plain.cl" >/dev/null
[ "$("$tmp/plain")" = plain ]
cat > "$tmp/web.cl" <<'CL'
fn main() {
    let r = std::http::get("http://127.0.0.1:1/");
    println!("asked");
}
CL
if CC="$tmp/cc" "$clack" build -o "$tmp/web" "$tmp/web.cl" > "$tmp/log" 2>&1; then echo "the test compiler found the headers"; exit 1; fi
grep -q 'curl/curl.h' "$tmp/log" || { cat "$tmp/log"; exit 1; }
# With the headers the same Clack compiles the part that it does not have inside.
if echo '#include <curl/curl.h>' | $real -E -x c - >/dev/null 2>&1; then
  CC=$real "$clack" build -o "$tmp/web" "$tmp/web.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
  [ "$("$tmp/web")" = asked ]
fi
echo "ok   Clack builds without the headers of libcurl"
