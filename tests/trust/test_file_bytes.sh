#!/usr/bin/env bash
# The short forms of fs take a byte buffer as well as a String, even with no other library in the program.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-file-bytes.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
export CLACK_CACHE_DIR="$tmp/cache"
cat > files.cl <<'CL'
fn main() {
    let v: Vec<u8> = vec![0u8, 255u8, 33u8];
    std::fs::write("data", &v).unwrap();
    std::fs::append("data", b"end").unwrap();
    std::fs::write_atomic("copy", "hello".as_bytes()).unwrap();
    assert!(v.len() == 3);
    let msg = std::fs::read_dir("not_here").unwrap_err();
    assert!(msg.contains("not_here"));
}
CL
printf '\000\377!end' >want
for mode in '' --release; do
    "$clack" run $mode files.cl
    cmp data want
    test "$(cat copy)" = hello
done
if "$clack" -e 'std::fs::write("wrong", 42).unwrap();' 2>err; then exit 1; fi
grep -q 'expected String or Vec<u8>' err
if "$clack" -e 'let text = std::fs::read_to_string("no_file_here")?;' 2>err; then exit 1; fi
grep -q 'no_file_here' err
echo 'ok  fs byte buffers and error details'
