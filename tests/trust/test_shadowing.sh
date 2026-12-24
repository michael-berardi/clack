#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import json, subprocess, sys, tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / 'shadow.cl'
    cmd = [sys.argv[1], 'verify', '--strict', '--json', src]

    def reject(function, code):
        src.write_text('const LIMIT: i64 = 3 + 4;\n' + function + '\nfn main() {}\n')
        run = subprocess.run(cmd, capture_output=True, text=True)
        assert run.returncode == 1, (function, run)
        errors = [d for d in json.loads(run.stdout)['diagnostics'] if d['level'] == 'error']
        assert any(d['code'] == code for d in errors), errors
        return next(d for d in errors if d['code'] == code)

    for ty, pat in [('Option<i64>', 'Some(LIMIT)'), ('i64', 'LIMIT')]:
        function = f'fn f(x: {ty}) -> i64 {{ match x {{ {pat} => 1, _ => 2 }} }}'
        fix = reject(function, 'CL5001')['fix']
        body = src.read_bytes()
        i, j = fix['byte_start'], fix['byte_end']
        assert body[i:j] == b'LIMIT' and i == body.rindex(b'LIMIT'), fix
        assert Path(fix['file']) == src and fix['replacement'], fix
        src.write_bytes(body[:i] + fix['replacement'].encode() + body[j:])
        result = subprocess.run(cmd, capture_output=True, text=True)
        assert result.returncode == 0, result

    reject('fn f() -> i64 ensures { result == LIMIT } { let LIMIT = 8; LIMIT }', 'CL5010')
PY
