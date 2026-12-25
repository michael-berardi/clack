#!/usr/bin/env bash
# library/libc against the C compiler of this machine: every constant, the width and sign of every type, the place of every field
# of every struct that C reads or writes in place, and the calls themselves.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-libc.XXXXXX"); trap 'if [ -n "${server:-}" ]; then kill "$server" 2>/dev/null || true; wait "$server" 2>/dev/null || true; fi; rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
mkdir -p "$tmp/p/src" "$tmp/work"
cp -R "$root/library/libc" "$tmp/libc"
printf '[package]\nname = "p"\nversion = "0.1.0"\nc_sources = ["src/check.c"]\n\n[dependencies]\nlibc = { path = "../libc" }\n' > "$tmp/p/clack.toml"
python3 -I - "$tmp" <<'PY'
import re, sys, platform
tmp = sys.argv[1]
mine = 'macos' if platform.system() == 'Darwin' else 'linux'
arch = 'aarch64' if platform.machine() in ('arm64', 'aarch64') else platform.machine()
lines = open(tmp + '/libc/src/lib.clack').read().split('\n')
consts, types, structs, links = [], [], {}, []
cfg, struct = None, None
for line in lines:
    m = re.match(r'#\[cfg\((?:all\()?target_os = "(\w+)"(?:, target_arch = "(\w+)"\))?\)\]', line)
    if m: cfg = m.groups(); continue
    links += re.findall(r'link_name\("(\w+)"\)', line)
    here = cfg is None or (cfg[0] == mine and cfg[1] in (None, arch))
    if struct is not None:
        if line == '}': struct = None
        elif here_struct: structs[struct].append(line.split()[1].rstrip(':'))
        continue
    if line.startswith('pub struct '):
        struct, here_struct = line.split()[2], here
        if here: structs[struct] = []
    elif here and line.startswith('pub const '): consts.append(line.split()[2].rstrip(':'))
    elif here and line.startswith('pub type '): types.append(line.split()[2])
    if not line.startswith(('#', 'impl', 'extern', ' ')): cfg = None
shim = open(tmp + '/libc/src/shim.c').read()
missing = [n for n in links if not re.search(r'\b%s\(' % n, shim)]
assert not missing, 'declared but not in shim.c: %s' % missing
# What C calls each of these.
c_name = {'c_void': 'unsigned char', 'c_char': 'char', 'c_short': 'short', 'c_int': 'int', 'c_uint': 'unsigned', 'c_long': 'long', 'c_double': 'double',
          'sighandler_t': 'size_t', 'DIR': 'unsigned char', 'pthread_t': 'uintptr_t', 'fsblksize_t': '__typeof__(((struct statfs *)0)->f_bsize)'}
text = '\n'.join(lines)
in_place = [n for n in structs if n != 'statfs' and not re.search(r'pub struct %s \{[^}]*\[' % n, text)]  # with an array: written out for the call, see libc_structs.cl
c_field = {('stat', 'st_atime_nsec'): 'st_atimespec.tv_nsec' if mine == 'macos' else 'st_atim.tv_nsec'}
for k in ('m', 'c', 'birthtime'):
    part = 'st_birthtimespec' if k == 'birthtime' else 'st_%stimespec' % k if mine == 'macos' else 'st_%stim' % k
    c_field[('stat', 'st_%stime_nsec' % ('' if k == 'birthtime' else k))] = part + '.tv_nsec'
    if k == 'birthtime': c_field[('stat', 'st_birthtime_nsec')] = part + '.tv_nsec'; c_field.pop(('stat', 'st_time_nsec'), None)
# Names that only fill room, or stand for an array.
room = {'pad0', 'pad1', 'pad2', 'unused0', 'unused1', 'unused2', 'st_qspare0', 'st_qspare1', 'ri_uuid0', 'ri_uuid1'}
c = '''#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#else
#include <sys/vfs.h>
#endif
void expect_values(void) {
'''
c += ''.join('    printf("%s %%lld\\n", (long long)(%s));\n' % (n, n) for n in consts)
c += ''.join('    if ((%s)-1 > 0) printf("%s %%llu\\n", (unsigned long long)(%s)-1); else printf("%s -1\\n");\n' % (t, n, t, n) for n, t in ((n, c_name.get(n, n)) for n in types) if n != 'c_double')
c += '    fflush(stdout);\n}\n'
clack = 'extern "C" {\n    #[axiom] #[link_name("expect_values")] fn expect_values();\n'
for s in in_place:
    tag = 'rusage_info_v2' if s == 'rusage_info_v2' else s
    c += 'int check_%s(const struct %s *p) {\n    int bad = 0;\n' % (s, tag)
    at = 0
    for i, f in enumerate(structs[s]):
        if f in room: continue
        c += '    if (p->%s != %d) { printf("wrong %s.%s\\n"); bad++; }\n' % (c_field.get((s, f), f), i + 1, s, f)
    c += '    fflush(stdout);\n    return bad;\n}\n'
    c += 'size_t size_%s(void) { return sizeof(struct %s); }\n' % (s, tag)
    last = structs[s][-1]
    c += 'size_t last_%s(void) { struct %s v; return sizeof(v) - (size_t)((char *)&v.%s - (char *)&v); }\n' % (s, tag, c_field.get((s, last), last) if last not in room else last) if last not in room else ''
    clack += '    #[axiom] #[link_name("check_%s")] fn check_%s(p: &libc::%s) -> i32;\n' % (s, s, s)
clack += '}\nfn main() {\n    unsafe { expect_values(); }\n    println!("--");\n'
clack += ''.join('    println!("%s {}", libc::%s);\n' % (n, n) for n in consts)
clack += ''.join('    println!("%s {}", (0i64 - 1) as libc::%s);\n' % (n, n) for n in types if n != 'c_double')
clack += '    println!("--");\n'
for s in in_place:
    clack += '    let %s_v = libc::%s {\n' % (s, s) + ''.join('        %s: %d,\n' % (f, i + 1) for i, f in enumerate(structs[s])) + '    };\n'
    clack += '    unsafe { println!("%s {}", check_%s(&%s_v)); }\n' % (s, s, s)
clack += '}\n'
open(tmp + '/p/src/check.c', 'w').write(c)
open(tmp + '/p/src/main.clack', 'w').write(clack)
open(tmp + '/counts', 'w').write('%d constants, %d types, %d structs in place' % (len(consts), len(types), len(in_place)))
PY
"$clack" build -o "$tmp/a" "$tmp/p" > "$tmp/log" 2>&1 || { echo "FAIL build"; cat "$tmp/log"; exit 1; }
"$tmp/a" > "$tmp/out"
python3 -I - "$tmp" <<'PY'
import sys
tmp = sys.argv[1]
c, clack, structs = open(tmp + '/out').read().split('--\n')
assert c == clack, 'differs from C:\n' + '\n'.join('C %s / Clack %s' % p for p in zip(c.split('\n'), clack.split('\n')) if p[0] != p[1])
assert structs and all(l.endswith(' 0') for l in structs.split('\n') if l), structs
print('ok   as the C compiler has them: ' + open(tmp + '/counts').read())
PY

# ---- the other processors and systems: what the C compilers here can say about them without running anything
python3 -I - "$tmp" <<'PY'
import re, shutil, subprocess, sys
tmp = sys.argv[1]
text = open(tmp + '/libc/src/lib.clack').read()
size = {'i8': 1, 'u8': 1, 'i16': 2, 'u16': 2, 'i32': 4, 'u32': 4, 'i64': 8, 'u64': 8, 'usize': 8, 'isize': 8, 'f64': 8}
c_name = {'c_void': 'unsigned char', 'c_char': 'char', 'c_short': 'short', 'c_int': 'int', 'c_uint': 'unsigned', 'c_long': 'long',
          'sighandler_t': 'size_t', 'DIR': 'unsigned char', 'pthread_t': 'uintptr_t', 'fsblksize_t': '__typeof__(((struct statfs *)0)->f_bsize)'}
def known(os, arch):
    out, cfg, struct = {'const': {}, 'type': {}, 'struct': {}}, None, None
    for line in text.split('\n'):
        m = re.match(r'#\[cfg\((?:all\()?target_os = "(\w+)"(?:, target_arch = "(\w+)"\))?\)\]', line)
        if m: cfg = m.groups(); continue
        here = cfg is None or (cfg[0] == os and cfg[1] in (None, arch))
        if struct:
            if line == '}': struct = None
            elif keep: out['struct'][struct].append(line.strip()[4:].rstrip(',').split(': ', 1))
            continue
        m = re.match(r'pub (const|type|struct) (\w+)(?:: \w+)?(?: = (.*);)?', line)
        if m and m[1] == 'struct': struct, keep = m[2], here
        if m and here: out[m[1]][m[2]] = [] if m[1] == 'struct' else m[3]
        if not line.startswith(('#', 'impl', 'extern', ' ')): cfg = None
    return out
def width(t, types):
    if t.startswith('*'): return 'usize'
    while t in types: t = types[t]
    return t
heads = open(tmp + '/libc/src/shim.c').read().split('// A text of Clack')[0]
def ask(os, arch, cc):
    has, c = known(os, arch), heads
    for n, v in has['const'].items(): c += '_Static_assert(%s == %s, "%s");\n' % (n, v, n)
    for n in has['type']:
        w = width(n, has['type'])
        if w == 'f64': continue
        t = c_name.get(n, n)
        c += '_Static_assert(sizeof(%s) == %d && ((%s)-1 < 0) == %d, "%s");\n' % (t, size[w], t, w[0] == 'i', n)
    for s, fields in has['struct'].items():
        if s == 'statfs': continue
        at = most = 0
        for f, t in fields:
            array = re.match(r'\[(\w+); (\d+)\]$', t); times = int(array[2]) if array else 1
            n = size[width(array[1] if array else t, has['type'])]
            at, most = (at + n - 1) // n * n, max(most, n)
            m = re.match(r'st_([amc]|birth)time(_nsec)?$', f)
            real = f if not m else 'st_%s%s.%s' % (m[1], 'timespec' if os == 'macos' else 'tim', 'tv_nsec' if m[2] else 'tv_sec')
            if f == 'ri_uuid0' or not re.match(r'(pad|unused|st_qspare|ri_uuid)\d$', f):
                real = 'ri_uuid' if f == 'ri_uuid0' else real
                c += '_Static_assert(__builtin_offsetof(struct %s, %s) == %d, "%s.%s");\n' % (s, real, at, s, f)
                if f != 'ri_uuid0': c += '_Static_assert(sizeof(((struct %s *)0)->%s) == %d, "%s.%s is as wide");\n' % (s, real, n * times, s, f)
            at += n * times
        c += '_Static_assert(sizeof(struct %s) == %d, "all of %s");\n' % (s, (at + most - 1) // most * most, s)
    r = subprocess.run([*cc, '-std=gnu11', '-fsyntax-only', '-x', 'c', '-'], input=c, text=True, capture_output=True)
    assert r.returncode == 0, (os, arch, cc, r.stderr[:3000])
    print('ok   %s on %s, as %s has it: %d values' % (os, arch, cc[0], c.count('_Static_assert')))
asked = []
if sys.platform == 'darwin':
    for arch in ('arm64', 'x86_64'): ask('macos', arch.replace('arm64', 'aarch64'), ['clang', '-arch', arch])
for arch in ('x86_64', 'aarch64'):
    cc = shutil.which(arch + '-linux-gnu-gcc')
    if not cc: print('skip linux on %s: there is no %s-linux-gnu-gcc' % (arch, arch)); continue
    ask('linux', arch, [cc.split('/')[-1]])
    if shutil.which('clang'):
        root = subprocess.run([cc, '-print-sysroot'], text=True, capture_output=True).stdout.strip()
        ask('linux', arch, ['clang', '--target=%s-unknown-linux-gnu' % arch] + (['--sysroot=' + root] if root else []))
PY
printf '[package]\nname = "p"\nversion = "0.1.0"\n\n[dependencies]\nlibc = { path = "../libc" }\n' > "$tmp/p/clack.toml"
# On Windows the package is there and empty: a program that names it builds, one that uses it is told.
printf '#[cfg(unix)]\nuse libc::getpid;\nfn main() { println!("here"); }\n' > "$tmp/p/src/main.clack"
sed -i.old '/^c_sources/d' "$tmp/p/clack.toml"
"$clack" check --target x86_64-pc-windows-gnu "$tmp/p" > "$tmp/log" 2>&1 || { echo "FAIL a program for Windows may not name libc"; cat "$tmp/log"; exit 1; }
echo 'fn main() { println!("{}", libc::EPERM); }' > "$tmp/p/src/main.clack"
if "$clack" build --target x86_64-pc-windows-gnu -o "$tmp/w" "$tmp/p" > "$tmp/log" 2>&1 || ! grep -q "libc::EPERM" "$tmp/log"; then echo "FAIL a call of libc on Windows is not refused"; cat "$tmp/log"; exit 1; fi
echo "ok   refused for Windows"
refuse() {  # what, a program, the code
  echo "$2" > "$tmp/p/src/main.clack"
  if "$clack" check "$tmp/p" > "$tmp/log" 2>&1 || ! grep -q "error\[$3\]" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; fi
}
refuse "a constant it does not have" 'fn main() { println!("{}", libc::NOPE); }' CL3005
refuse "the same in a pattern" 'fn main() { match 3 { libc::NOPE => {}, _ => {} } }' CL3005
refuse "the same in a use" 'use libc::NOPE; fn main() {}' CL3005
refuse "the same through a renamed package" 'use libc as c; fn main() { let x = c::NOPE; }' CL3005
refuse "a type it does not have" 'fn f(x: libc::nope_t) {} fn main() {}' CL3003
refuse "a function it does not have" 'fn main() { unsafe { libc::nope(); } }' CL3009
refuse "a function it does not have, as a value" 'fn main() { let f = libc::nope; }' CL3005
echo "ok   names it does not have are refused by check"

# ---- the calls
cp "$root/tests/trust/libc_calls.cl" "$tmp/p/src/main.clack"
printf '[package]\nname = "p"\nversion = "0.1.0"\n\n[dependencies]\nlibc = { path = "../libc" }\n' > "$tmp/p/clack.toml"
python3 -I -c 'import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.bind(sys.argv[1]); s.listen(8); time.sleep(120)' "$tmp/work/sock" & server=$!
for _ in $(seq 100); do [ -S "$tmp/work/sock" ] && break; sleep 0.1; done
"$clack" build -o "$tmp/calls" "$tmp/p" > "$tmp/log" 2>&1 || { echo "FAIL build of the calls"; cat "$tmp/log"; exit 1; }
"$tmp/calls" "$tmp/work" > "$tmp/out" 2>&1 || { echo "FAIL the calls (exit $?)"; cat "$tmp/out"; exit 1; }
if grep -v '^ok ' "$tmp/out"; then echo "FAIL the calls"; exit 1; fi
echo "ok   $(wc -l < "$tmp/out" | tr -d ' ') checks of the calls"

# ---- what C gives and is given by address: the same programs as with rustc
printf 'int main(void){return 0;}\n' > "$tmp/t.c"; checked=""
export HOME=$(python3 -I -c 'import os,pwd; print(pwd.getpwuid(os.getuid()).pw_dir)')  # a program below compares them
if "${CC:-cc}" -fsanitize=address "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  printf '#!/bin/sh\nexec %s "$@" -fsanitize=address -g\n' "${CC:-cc}" > "$tmp/cc-address"; chmod +x "$tmp/cc-address"; checked="$tmp/cc-address"
fi
for name in pointers structs hooks; do
  # root may become another user
  if [ "$(id -u)" = 0 ]; then sed 's/^Err(PermissionDenied)$/Ok(ExitStatus(unix_wait_status(0)))/' "$root/tests/trust/libc_$name.txt"; else cat "$root/tests/trust/libc_$name.txt"; fi > "$tmp/want"
  for cc in "" $checked; do
  if [ "$(uname -s)" = Darwin ]; then cp "$root/tests/trust/libc_$name.cl" "$tmp/p/src/main.clack"; else sed 's/__error/__errno_location/' "$root/tests/trust/libc_$name.cl" > "$tmp/p/src/main.clack"; fi
  if [ -n "$cc" ]; then env CC="$cc" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-address" "$clack" build -o "$tmp/a" "$tmp/p" > "$tmp/log" 2>&1
  else "$clack" build -o "$tmp/a" "$tmp/p" > "$tmp/log" 2>&1; fi || { echo "FAIL build of $name"; cat "$tmp/log"; exit 1; }
  ASAN_OPTIONS=detect_leaks=0 "$tmp/a" > "$tmp/out" 2> "$tmp/err" && diff "$tmp/want" "$tmp/out" && ! grep -q Sanitizer "$tmp/err" || { echo "FAIL $name ${cc##*/}"; head -30 "$tmp/err"; exit 1; }
done; echo "ok   libc_$name.cl"; done
refused() {
  printf 'fn main() { %s }\n' "$1" > "$tmp/p/src/main.clack"
  [ "$(uname -s)" = Darwin ] || { sed 's/__error/__errno_location/' "$tmp/p/src/main.clack" > "$tmp/m"; mv "$tmp/m" "$tmp/p/src/main.clack"; }
  if "$clack" build -o "$tmp/a" "$tmp/p" > "$tmp/log" 2>&1; then echo "FAIL builds: $1"; exit 1; fi
  grep -qF "$2" "$tmp/log" || { echo "FAIL $1"; cat "$tmp/log"; exit 1; }
}
refused 'let e = unsafe { libc::__error() }; println!("{}", *e);' 'requires an unsafe block'
refused 'let e = unsafe { libc::__error() }; let r = unsafe { &mut *e }; *r = 3;' 'error'
refused 'let e = unsafe { libc::readdir(libc::fdopendir(3)) }; let d = unsafe { *e };' 'one field by field'
refused 'let s: String = unsafe { std::mem::zeroed() }; println!("{}", s);' 'zeros are no value of String'
refused 'let c = std::ffi::CStr::from_ptr(libc::__error() as *const i8); println!("{:?}", c);' 'requires an unsafe block'
printf 'fn main() { let p: *const i32 = std::ptr::null(); println!("{}", unsafe { *p }); }\n' > "$tmp/p/src/main.clack"
"$clack" build -o "$tmp/a" "$tmp/p" > "$tmp/log" 2>&1 || { echo "FAIL build of a null pointer"; cat "$tmp/log"; exit 1; }
if "$tmp/a" > "$tmp/out" 2>&1; then echo "FAIL a null pointer was read"; exit 1; fi
grep -q 'null pointer dereference' "$tmp/out" || { echo "FAIL null pointer"; cat "$tmp/out"; exit 1; }
echo "ok   what a raw pointer may not do is refused"
