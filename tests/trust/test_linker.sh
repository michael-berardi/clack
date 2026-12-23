#!/usr/bin/env bash
# The programs that Clack links itself: other tools can work on them, they are the same every time, and what is unusual goes to the system's linker.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
clack=$(cd "$(dirname "$clack")" && pwd)/$(basename "$clack")
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-linker.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
fail() { echo "FAIL $1"; exit 1; }
cat > "$tmp/p.cl" <<'CL'
struct P { name: String, at: Vec<i64> }
const WORDS: [&str; 3] = ["alpha", "beta", "gamma"];
fn main() {
    let mut p = P { name: format!("{}!", WORDS[1]), at: vec![1, 2, 3] };
    for i in 0..5 { p.at.push(i * i); }
    println!("{} {} {}", p.name, p.at.len(), (2.0f64).sqrt());
}
CL
cd "$tmp"
"$clack" run p.cl > want
for how in "" "--release" "--strip" "--release --strip"; do
  "$clack" build --no-cache $how -o a p.cl > log 2>&1 || { cat log; exit 1; }
  ./a | diff want - || fail "$how"
  for tool in strip objcopy; do
    command -v $tool > /dev/null || continue
    cp a b; if [ $tool = strip ]; then strip b 2> log; else objcopy --strip-debug b 2> log; fi
    ./b | diff want - || fail "$tool after a build with '$how'"
  done
  if [ "$(uname -s)" = Linux ]; then
    "$clack" build --no-cache $how -o b p.cl > log 2>&1; cmp a b || fail "two builds with '$how' differ"
  fi
  ! LC_ALL=C strings -a a | grep -F '.clack-' | grep -v '^%s\.clack-XXXXXX$' || fail "the folder a build worked in is named with '$how'"
done
echo "ok   strip, objcopy, the same twice, no temporary folder"
[ "$(uname -s)" = Linux ] || exit 0

cat > link.c <<'C'
#include "clack.h"
#include "linker.h"
int main(int c, char **v) {
    LinkInput in[8]; LinkOptions o = {.name = "x", .symbols = true}; char why[256]; int n = 0;
    for (int i = 2; i < c; ++i) { size_t len = 0; char *d = clack_read_file_all(v[i], &len); if (!d) return 2; in[n++] = (LinkInput){.data = (uint8_t *)d, .len = len, .name = v[i]}; }
    if (clack_link_native(in, n, &o, v[1], why, sizeof why)) { puts("linked"); return 0; }
    printf("refused: %s\n", why); return 0;
}
C
cc=${CC:-cc}
$cc -std=gnu11 -w -I"$root/compiler" -I"$root/runtime" link.c "$root/compiler/elf.c" "$root/compiler/common.c" -o link -lm -ldl -pthread
says() {  # what, expected, C source, options
  printf '%s\n' "$3" > o.c; $cc -fPIC ${4:-} -c o.c -o o.o
  local said; said=$(./link out o.o); case $said in "$2"*) ;; *) fail "$1: $said";; esac
  if [ "$said" = linked ]; then chmod +x out; ./out > got || true; $cc o.c -o sys; ./sys > want || true; diff want got || fail "$1"; fi
}
says "constants" linked '#include <stdio.h>
static const char *const w[] = {"one", "two", "one", ""}; int main(void) { for (int i = 0; i < 4; ++i) puts(w[i]); return 0; }'
says "start-up code" refused '#include <stdio.h>
__attribute__((constructor)) static void a(void) { puts("a"); } int main(void) { return 0; }'
for name in .ctors .dtors .init_array.5 .preinit_array .fini; do says "$name" refused "static void f(void) {} __attribute__((section(\"$name\"), used)) static void (*p)(void) = f; int main(void) { return 0; }"; done
says "a function of the C library" "refused: it has a function of the C library" '#include <stdlib.h>
static char pool[99]; void *malloc(size_t n) { (void)n; return pool; } int main(void) { return 0; }'
says "thread-local data" refused '_Thread_local int x = 4; int main(void) { return x; }'
# Every number in the tables of an object may be wrong.
printf '#include <stdio.h>\nstatic const char *const w[] = {"here", "there"}; int main(int c, char **v) { (void)v; puts(w[c - 1]); return 0; }\n' > o.c; $cc -fPIC -g -c o.c -o o.o
python3 - <<'PY'
import struct, subprocess
good = open('o.o', 'rb').read()
shoff, = struct.unpack_from('<Q', good, 40); num, names = struct.unpack_from('<HH', good, 60)
heads = [struct.unpack_from('<IIQQQQIIQQ', good, shoff + 64 * i) for i in range(num)]
def link(data):
    open('bad.o', 'wb').write(data)
    p = subprocess.run(['./link', 'bad', 'bad.o'], capture_output=True, text=True)
    assert p.returncode == 0, p.returncode
    return p.stdout
assert link(good) == 'linked\n'
label = lambda h: good[heads[names][4] + h[0]:].split(b'\0')[0].decode()
tried = 0
for h in heads:
    if h[1] != 4 or label(h) == '.rela.eh_frame': continue
    for value in (0xfffffffffffffffc, 0xfffffffffffffff8, 0xffffffffffffffff, h[5] + (1 << 40)):
        data = bytearray(good); struct.pack_into('<Q', data, h[4], value); tried += 1
        # What no part of the program refers to is not looked at.
        assert link(bytes(data)).startswith('refused'), (label(h), hex(value))
frame = next(i for i, h in enumerate(heads) if label(h) == '.eh_frame')
data = bytearray(good); struct.pack_into('<I', data, shoff + 64 * frame + 4, 8); struct.pack_into('<Q', data, shoff + 64 * frame + 24, 1 << 50)
assert link(bytes(data)).startswith('refused')
assert tried
PY
echo "ok   what is unusual or damaged is refused"
