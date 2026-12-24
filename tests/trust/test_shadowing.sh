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

    # A constant that is worked out is compared, as in Rust, and nothing false is proved of it.
    for ty, pat, seven, eight in [('Option<i64>', 'Some(LIMIT)', 'Some(7)', 'Some(8)'), ('i64', 'LIMIT', '7', '8')]:
        body = f'fn f(x: {ty}) -> i64 %s {{{{ match x {{{{ {pat} => 1, _ => 2 }}}} }}}}'.replace('{{', '{').replace('}}', '}')
        src.write_text('const LIMIT: i64 = 3 + 4;\n' + body % '' + f'\nfn main() {{ println!("{{}} {{}}", f({seven}), f({eight})); }}\n')
        run = subprocess.run([sys.argv[1], 'run', src], capture_output=True, text=True)
        assert run.stdout == '1 2\n', run
        reject(body % 'ensures { result == 2 }', 'CL5010')
    reject('fn f(x: i64) -> i64 { match x { LIMIT @ 1 => 1, _ => 2 } }', 'CL5001')

    reject('fn f() -> i64 ensures { result == LIMIT } { let LIMIT = 8; LIMIT }', 'CL5010')
PY
