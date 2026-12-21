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
PY
