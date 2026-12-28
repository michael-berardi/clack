#!/usr/bin/env bash
# `std::fs::copy` on APFS makes a clone: a copy takes no room of its own until one of the two changes. Both ways to write it, with
# Rust's paths and with plain texts, copy into an existing file and through a link as before.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=${CLACK:-$PWD/build/clack}; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
cat > "$WORK/plain.cl" <<'CL'
fn main() { let a: Vec<String> = std::env::args().collect(); std::fs::copy(a[1].as_str(), a[2].as_str()).unwrap(); }
CL
cat > "$WORK/rust.cl" <<'CL'
use std::path::Path;
fn main() { let a: Vec<String> = std::env::args().collect(); let n: u64 = std::fs::copy(Path::new(&a[1]), Path::new(&a[2])).unwrap(); assert_eq!(n, std::fs::metadata(&a[1]).unwrap().len()); }
CL
cd "$WORK"
head -c 4000000 /dev/urandom > from; chmod 640 from; : > empty
clones=""
if [ "$(uname)" = Darwin ]; then
  cat > own.c <<'C'
#include <stdint.h>
#include <stdio.h>
#include <sys/attr.h>
#include <unistd.h>
int main(int n, char **v) {  /* the bytes that only this file has */
    struct attrlist want = {.bitmapcount = ATTR_BIT_MAP_COUNT, .forkattr = ATTR_CMNEXT_PRIVATESIZE};
    struct __attribute__((packed)) { uint32_t len; int64_t own; } got = {0};
    if (n != 2 || getattrlist(v[1], &want, &got, sizeof got, FSOPT_ATTR_CMN_EXTENDED)) return 1;
    printf("%lld\n", (long long)got.own); return 0;
}
C
  cc -o own own.c
  if cp -c from probe 2> /dev/null && [ "$(./own probe)" = 0 ]; then clones=1; fi
  rm -f probe
fi
for p in plain rust; do
  "$CLACK" build -o "$p" "$p.cl" > log 2>&1 || { cat log; echo "FAIL $p does not build"; exit 1; }
  ./"$p" from "$p.new"; cmp from "$p.new"
  [ "$(ls -l "$p.new" | cut -c1-10)" = "-rw-r-----" ] || { echo "FAIL $p: the mode of a copy"; exit 1; }
  if [ -n "$clones" ]; then [ "$(./own "$p.new")" = 0 ] || { echo "FAIL $p: a copy has $(./own "$p.new") bytes of its own"; exit 1; }; fi
  sum=$(cksum < from); printf x >> "$p.new"
  [ "$(cksum < from)" = "$sum" ] || { echo "FAIL $p: a change of the copy reached the original"; exit 1; }
  head -c 5000000 /dev/zero > "$p.old"; ln -s "$p.old" "$p.link"
  ./"$p" from "$p.link"; cmp from "$p.old"; [ -L "$p.link" ] || { echo "FAIL $p: the link was replaced"; exit 1; }
  ./"$p" empty "$p.none"; [ -f "$p.none" ] && [ ! -s "$p.none" ] || { echo "FAIL $p: an empty file"; exit 1; }
done
echo "ok   a copy of a file${clones:+ shares its blocks}"
