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
PY
