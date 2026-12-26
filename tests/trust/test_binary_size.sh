#!/usr/bin/env bash
# Check the real release programs, including the output that each benchmark measures.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-size.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
host=$(uname -sm)
fail() { echo "FAIL $*" >&2; exit 1; }

budget() {
    local bytes
    bytes=$(wc -c < "$1" | tr -d ' ')
    echo "$(basename "$1") $bytes bytes"
    if [ "$host" = "Darwin arm64" ] && [ "$bytes" -ge "$2" ]; then
        fail "$1 must be smaller than $2 bytes"
    fi
}

check() {
    local name=$1 source=$2 expected=$3 limit=$4
    "$clack" build --release --no-cache -v -o "$tmp/$name" "$source" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "$name build"; }
    "$tmp/$name" > "$tmp/out" 2> "$tmp/err" || { cat "$tmp/err"; fail "$name run"; }
    [ ! -s "$tmp/err" ] || { cat "$tmp/err"; fail "$name wrote to stderr"; }
    printf '%s\n' "$expected" | diff -u - "$tmp/out" || fail "$name output"
    budget "$tmp/$name" "$limit"
    if [ "$host" = "Darwin arm64" ]; then
        if grep -F "using the system's linker" "$tmp/log"; then fail "$name linker"; fi
        otool -l "$tmp/$name" > "$tmp/layout"
        if [ "$name" != get ] && grep -Eq 'sectname __data$' "$tmp/layout"; then fail "$name has initialized data"; fi
        nm "$tmp/$name" > "$tmp/names"
        case "$name" in
            json) if grep -q ' _clack_json_clone$' "$tmp/names"; then fail "parse kept the deep clone"; fi ;;
            panic) if grep -q ' _mmap$' "$tmp/names"; then fail "panic kept the heap"; fi ;;
            get) if grep -q ' _clack_json_parse$' "$tmp/names"; then fail "GET kept the JSON parser"; fi ;;
        esac
    fi
}

check hello "$root/examples/hello" 'Hello from Clack!' 40000
check sieve "$root/bench/suite/sieve/main.clack" 'primes=3562115' 40000
check radix "$root/bench/suite/radix/main.clack" 'sorted=true check=514297100' 40000
check json "$root/bench/suite/json/main.clack" 'in=9943281 items=95000 out=9943281' 72000
cat > "$tmp/panic.cl" <<'CL'
fn main() {
    if std::time::monotonic_ns() < 0 { panic!("bad clock"); }
    println!("ok");
}
CL
check panic "$tmp/panic.cl" ok 40000
# A quoted link name still selects its module even though ordinary strings do not.
cat > "$tmp/alias.cl" <<'CL'
extern "C" {
    #[axiom]
    #[link_name("clack_thread_available_parallelism")]
    fn count_cores() -> i64;
}
fn main() { println!("{}", unsafe { count_cores() } > 0); }
CL
check alias "$tmp/alias.cl" true 40000
if echo '#include <curl/curl.h>' | "${CC:-cc}" -E -x c - >/dev/null 2>&1; then
    # An empty URL exercises the GET entry point without contacting a server.
    cat > "$tmp/get.cl" <<'CL'
fn main() {
    let r = std::http::get("");
    println!("{} {}", r.ok, r.error_kind);
}
CL
    check get "$tmp/get.cl" 'false invalid' 96000
fi
# Verify --opt-size shrinks json by another full page (< 60 KiB).
"$clack" build --release --opt-size --strip --no-cache -o "$tmp/json_oz" "$root/bench/suite/json/main.clack" >/dev/null
budget "$tmp/json_oz" 60000
# Stripped release compiler binary must stay below the 0.9.1 baseline (4,725,384 bytes).
cp "$clack" "$tmp/clack_stripped"
if [ "$(uname -s)" = Darwin ]; then strip -x "$tmp/clack_stripped"; fi
budget "$tmp/clack_stripped" 4725384
echo "ok   release binary sizes and exact output"
