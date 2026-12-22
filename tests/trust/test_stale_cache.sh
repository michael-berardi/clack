#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import hashlib, json, os, re, subprocess, sys, tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    cache = work / 'cas'
    src, exe, report = (work / f for f in ('main.cl', 'out', 'evidence.json'))
    os.environ['CLACK_CACHE_DIR'] = str(cache)

    def build(value, status, *flags):
        src.write_text(f'fn checked() -> i64 ensures {{ result == {value} }} {{ {value} }}\n'
                       'fn main() { println!("{}", checked()); }\n')
        run = subprocess.run([sys.argv[1], 'build', '--strict', '-v', *flags, src, '-o', exe,
                              '--emit-evidence', report], text=True, stderr=subprocess.PIPE)
        assert run.returncode == 0, run.stderr
        match = re.search(r'clack: cache ' + status + r' ([0-9a-f]{64})\b', run.stderr)
        assert match, run.stderr
        key = match.group(1)
        data = json.loads(report.read_text())
        assert data['sources'][0]['sha256'] == hashlib.sha256(src.read_bytes()).hexdigest()
        assert data['binary_sha256'] == hashlib.sha256(exe.read_bytes()).hexdigest()
        assert (cache / ('bin-' + key)).read_bytes() == exe.read_bytes()
        assert subprocess.check_output([exe], text=True) == f'{value}\n'
        assert re.fullmatch('[0-9a-f]{64}', data['mir_sha256'])
        return key, data['mir_sha256'], data['binary_sha256']

    original = build(41, 'miss')
    assert build(41, 'hit') == original
    edited = build(42, 'miss')
    assert all(a != b for a, b in zip(original, edited)), (original, edited)
    # Optimization changes code generation, not the input MIR being proved.
    release = build(42, 'miss', '--release')
    assert release[0] != edited[0] and release[2] != edited[2], (edited, release)
    assert build(42, 'hit', '--release') == release
    assert build(41, 'hit') == original

    # A cached proof must not survive an edit that falsifies the contract.
    src.write_text(src.read_text().replace('{ 41 }', '{ 42 }'))
    exe.unlink()
    report.unlink()
    bad = subprocess.run([sys.argv[1], 'build', '--strict', src, '-o', exe, '--emit-evidence', report],
                         text=True, capture_output=True)
    assert bad.returncode == 1 and 'CL5010' in bad.stderr, bad
    assert not exe.exists() and not report.exists()

    # The C side of a project: headers, the headers those include, and a library found through -L.
    project = work / 'native'
    for folder in ('src', 'c', 'inc', 'lib'):
        (project / folder).mkdir(parents=True)
    (project / 'clack.toml').write_text('[package]\nname = "native"\nversion = "0.1.0"\nedition = "2026"\nentry = "src/main.cl"\n'
                                        '[build]\nc_sources = ["c/n.c"]\nc_flags = ["-Iinc", "-Llib"]\nlink_libs = ["extra"]\n')
    (project / 'src/main.cl').write_text('extern "C" { #[axiom] fn n() -> i64; }\nfn main() { println!("{}", unsafe { n() }); }\n')
    (project / 'c/n.c').write_text('#include <stdint.h>\n#include "near.h"\n  #  include <far.h>\nint64_t extra(void);\nint64_t n(void) { return NEAR + FAR + extra(); }\n')
    (project / 'c/near.h').write_text('#include "deep.h"\n')

    def native(near, far, extra):
        (project / 'c/deep.h').write_text(f'#define NEAR {near}\n')
        (project / 'inc/far.h').write_text(f'#define FAR {far}\n')
        (work / 'extra.c').write_text(f'long long extra(void) {{ return {extra}; }}\n')
        subprocess.run(['cc', '-c', work / 'extra.c', '-o', work / 'extra.o'], check=True)
        (project / 'lib/libextra.a').unlink(missing_ok=True)
        subprocess.run(['ar', 'rcs', project / 'lib/libextra.a', work / 'extra.o'], check=True, stderr=subprocess.DEVNULL)
        run = subprocess.run([sys.argv[1], 'build', '-v', project, '-o', exe], text=True, stderr=subprocess.PIPE)
        assert run.returncode == 0, run.stderr
        return subprocess.check_output([exe], text=True).strip(), 'clack: cache hit' in run.stderr

    assert native(1, 10, 100) == ('111', False)
    assert native(1, 10, 100)[0] == '111'
    assert native(2, 10, 100) == ('112', False), 'a header included by a header'
    assert native(2, 20, 100) == ('122', False), 'a header found through -I'
    assert native(2, 20, 200) == ('222', False), 'a library found through -L'

    # Every other way the C compiler comes by a header or a library. Each case: files, manifest lines, environment, the edit.
    def case(what, files, build_lines, edit, env=(), expect='hit'):
        root = Path(tempfile.mkdtemp(dir=tmp)).resolve()
        lib = 'long long lib(void) { return 7; }\n'
        files = {'src/main.cl': 'extern "C" { #[axiom] fn n() -> i64; }\nfn main() { println!("{}", unsafe { n() }); }\n',
                 'clack.toml': '[package]\nname = "one"\nversion = "0.1.0"\nedition = "2026"\nentry = "src/main.cl"\n[build]\nc_sources = ["c/n.c"]\n' + build_lines, **files}
        for name, text in files.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_text(text.replace('@', str(root)))
        def archive(value):
            (root / 'ext').mkdir(exist_ok=True)
            (root / 'l.c').write_text(lib.replace('7', str(value)))
            subprocess.run(['cc', '-c', root / 'l.c', '-o', root / 'l.o'], check=True)
            (root / 'ext/libone.a').unlink(missing_ok=True)
            subprocess.run(['ar', 'rcs', root / 'ext/libone.a', root / 'l.o'], check=True, stderr=subprocess.DEVNULL)
        archive(7)
        def once():
            run = subprocess.run([sys.argv[1], 'build', '-v', '-o', root / 'out', '.'], cwd=root, text=True, stderr=subprocess.PIPE, timeout=60,
                                 env={**os.environ, **{k: v.replace('@', str(root)) for k, v in env}})
            assert run.returncode == 0, (what, run.stderr)
            return subprocess.check_output([root / 'out'], text=True).strip(), 'hit' if 'clack: cache hit' in run.stderr else 'miss' if 'clack: cache miss' in run.stderr else 'uncached'
        assert once() == ('7', 'miss' if expect == 'hit' else expect), what
        assert once() == ('7', expect), what
        if edit == 'archive':
            archive(8)
        elif edit:
            (root / edit).write_text((root / edit).read_text().replace('7', '8') if (root / edit).exists() else '')
        if edit:
            assert once() == ('8', 'miss' if expect == 'hit' else expect), what

    source = '#include <stdint.h>\n#include "v.h"\nint64_t n(void) { return V; }\n'
    value = '#define V 7\n'
    case('#include_next', {'c/n.c': source.replace('"v.h"', '<v.h>'), 'one/v.h': '#include_next <v.h>\n', 'two/v.h': value}, 'c_flags = ["-Ione", "-Itwo"]\n', 'two/v.h')
    case('-include', {'c/n.c': source.replace('#include "v.h"\n', ''), 'c/v.h': value}, 'c_flags = ["-include", "@/c/v.h"]\n', 'c/v.h')
    for variable in ('CPATH', 'C_INCLUDE_PATH'):
        case(variable, {'c/n.c': source, 'far/v.h': value}, '', 'far/v.h', [(variable, '/nowhere:@/far')])
    case('a name only the preprocessor knows', {'c/n.c': source.replace('#include "v.h"', '#define NAME "v.h"\n#include NAME'), 'c/v.h': value}, '', 'c/v.h')
    links = {'c/n.c': '#include <stdint.h>\nlong long lib(void);\nint64_t n(void) { return lib(); }\n'}
    # The GNU linker takes from a library only what it already misses, and options come before the program.
    first = '' if sys.platform == 'darwin' else '"-Wl,-u,lib", '
    case('LIBRARY_PATH', links, 'link_libs = ["one"]\n', 'archive', [('LIBRARY_PATH', '@/ext')])
    case('-L and -l among the options', links, f'c_flags = [{first}"-Lext", "-lone"]\n', 'archive')
    case('a file named in a linker option', links, f'c_flags = [{first}"-Wl,@/ext/libone.a"]\n', 'archive')
    case('an include cycle under two spellings', {'c/n.c': source, 'c/s/x.h': '', 'c/v.h': '#ifndef H\n#define H\n#include "s/../v.h"\n#include "./v.h"\n#define V 7\n#endif\n'}, '', 'c/v.h')
    case('a comment before the directive', {'c/n.c': source.replace('#include "v.h"', '/* local */ #include "v.h"'), 'c/v.h': value}, '', 'c/v.h')
    case('a byte-order mark', {'c/n.c': '\ufeff#include "v.h"\nlong long n(void) { return V; }\n', 'c/v.h': value}, '', 'c/v.h')
    case('a header that a forced header includes', {'c/n.c': source.replace('#include "v.h"\n', ''), 'c/w.h': '#include "v.h"\n', 'c/v.h': value}, 'c_flags = ["-include", "@/c/w.h"]\n', 'c/v.h')
    case('a file whose mere presence counts', {'c/n.c': '#if __has_include("w.h")\n#define V 8\n#else\n#define V 7\n#endif\nlong long n(void) { return V; }\n'}, '', 'c/w.h')
    case('a file the assembler reads', {'c/n.c': source.replace('return V;', 'return V; /**/ } __asm__(".if 0\\n.incbin \\"none\\"\\n.endif"); int64_t unused(void) { return 0;'), 'c/v.h': value}, '', 'c/v.h', expect='uncached')
    case('a library the linker is told to find', links, f'c_flags = [{first}"-Wl,-L@/ext,-lone"]\n', 'archive', expect='uncached')
    if sys.platform == 'darwin':
        kit = {'c/n.c': source.replace('"v.h"', '<Kit/v.h>'), 'fw/Kit.framework/Headers/v.h': value}
        case('a framework header', kit, 'c_flags = ["-Ffw"]\n', 'fw/Kit.framework/Headers/v.h')
    # Without any C source, a forced header still reaches the generated program.
    case('a forced header alone', {'src/main.cl': 'extern "C" { #[axiom] fn n() -> i64; }\nfn main() { println!("{}", unsafe { n() }); }\n', 'clack.toml': '[package]\nname = "one"\nversion = "0.1.0"\nedition = "2026"\nentry = "src/main.cl"\n[build]\nc_flags = ["-include", "@/v.h"]\n', 'v.h': 'static __INT64_TYPE__ n(void) { return 7; }\n'}, '', 'v.h')
    main = {'src/main.cl': 'extern "C" { #[axiom] fn n() -> i64; }\nfn main() { println!("{}", unsafe { n() }); }\n', 'clack.toml': '[package]\nname = "one"\nversion = "0.1.0"\nedition = "2026"\nentry = "src/main.cl"\n'}
    case('a macro in a header that a forced header includes', {**main, 'clack.toml': main['clack.toml'] + '[build]\nc_flags = ["-include", "@/w.h"]\n',
         'w.h': 'static __INT64_TYPE__ v7(void) { return 7; }\nstatic __INT64_TYPE__ v8(void) { return 8; }\n#include "v.h"\n', 'v.h': '#define n v7\n'}, '', 'v.h')
    case('a header folder in the environment, no C source', {**main, 'far/math.h': '#include_next <math.h>\nstatic __INT64_TYPE__ n(void) { return 7; }\n'}, '', 'far/math.h', [('CPATH', '@/far')])
    case('a device in a branch that is never taken', {'c/n.c': source.replace('#include "v.h"', '#if 0\n#include "/dev/zero"\n#endif\n#define V 7')}, '', None)
PY
