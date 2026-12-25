#!/usr/bin/env bash
# The C functions behind the standard library have the parameters and results that clack_std.cl says. A list handed over by value where a
# pointer is meant works on arm64 and on Windows, and crashes on Linux on x86-64.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "$root/runtime" <<'PY'
import pathlib, re, sys
folder = pathlib.Path(sys.argv[1])
IN_C = {'&str': 'ClackString', 'bool': 'bool', 'usize': 'size_t', '()': 'void', 'String': 'ClackString', '&mut String': 'ClackString *', '&mut bool': 'bool *'}
IN_C |= {f'{s}{n}': f'{"u" if s == "u" else ""}int{n}_t' for s in 'iu' for n in (8, 16, 32, 64)}
def in_c(t):
    if t.startswith(('&[', '&mut [', '&mut Vec<')): return 'ClackVec *'
    if t.startswith('Vec<'): return 'ClackVec'
    if t.startswith('*'): return 'size_t'
    return IN_C.get(t) or (IN_C[t[5:]] + ' *' if t.startswith('&mut ') else f'? ({t})')
def split(s):
    out, deep = [''], 0
    for ch in s:
        deep += (ch in '(<[') - (ch in ')>]')
        if ch == ',' and not deep: out.append('')
        else: out[-1] += ch
    return [x.strip() for x in out if x.strip() not in ('', 'void')]
c = '\n'.join(re.sub(r'/\*.*?\*/', '', p.read_text(encoding='utf-8'), flags=re.S) for p in sorted(folder.glob('clack_*.[ch]')))
seen, wrong = 0, []
for name, takes, gives in re.findall(r'#\[axiom\]\s*fn (clack_std_\w+)\(([^)]*(?:\([^)]*\)[^)]*)*)\)\s*(?:->\s*([^;]+))?;', (folder / 'clack_std.cl').read_text(encoding='utf-8')):
    want = ([in_c(p.split(':', 1)[1].strip()) for p in split(takes)], in_c((gives or '()').strip()))
    found = re.findall(r'^(?:extern )?(\w+ \*?)%s\(([^;{]*?)\)\s*[;{]' % name, c, flags=re.M)
    if not found: wrong.append(f'{name}: not found'); continue
    for result, params in found:
        have = ([re.sub(r'\s*\b\w+$', '', re.sub(r'\bconst ', '', p)).strip() for p in split(params)], result.strip())
        if have != want: wrong.append(f'{name}: C has {have}, clack_std.cl {want}')
    seen += 1
for w in wrong: print(w)
if wrong or seen < 150: sys.exit(f'FAIL the C functions of std ({seen} found)')
print(f'ok   {seen} C functions of std have the types that clack_std.cl says')
PY
