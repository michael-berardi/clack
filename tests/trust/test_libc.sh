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
lines = open(tmp + '/libc/src/lib.clack').read().split('\n')
consts, types, structs, links = [], [], {}, []
cfg, struct = None, None
for line in lines:
    m = re.match(r'#\[cfg\(target_os = "(\w+)"\)\]', line)
    if m: cfg = m.group(1); continue
    links += re.findall(r'link_name\("(\w+)"\)', line)
    here = cfg in (None, mine)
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
in_place = [n for n in structs if n not in ('statfs', 'sockaddr_un')]
c_field = {('stat', 'st_atime_nsec'): 'st_atimespec.tv_nsec' if mine == 'macos' else 'st_atim.tv_nsec'}
for k in ('m', 'c', 'birthtime'):
    part = 'st_birthtimespec' if k == 'birthtime' else 'st_%stimespec' % k if mine == 'macos' else 'st_%stim' % k
    c_field[('stat', 'st_%stime_nsec' % ('' if k == 'birthtime' else k))] = part + '.tv_nsec'
    if k == 'birthtime': c_field[('stat', 'st_birthtime_nsec')] = part + '.tv_nsec'; c_field.pop(('stat', 'st_time_nsec'), None)
# Names that only fill room, or stand for an array.
room = {'pad1', 'pad2', 'unused0', 'unused1', 'st_qspare0', 'st_qspare1', 'ri_uuid0', 'ri_uuid1'}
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
