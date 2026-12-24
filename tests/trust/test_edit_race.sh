#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import hashlib, json, os, subprocess, sys, tempfile, threading
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    os.environ['CLACK_CACHE_DIR'] = str(work / 'cas')
    src, stage, exe, report = (work / f for f in ('main.cl', 'next', 'out', 'report.json'))
    versions = [b'fn main() { println!("v1"); }\n', b'fn main() { println!("v2"); }\n']
    outputs = {hashlib.sha256(v).hexdigest(): f'v{i}\n' for i, v in enumerate(versions, 1)}
    src.write_bytes(versions[0])
    stop = threading.Event()
    writes = 0

    def edit():
        global writes
        while not stop.wait(0.001):
            stage.write_bytes(versions[(writes + 1) % 2])
            os.replace(stage, src)  # An editor's atomic save, never a truncated file.
            writes += 1

    writer = threading.Thread(target=edit)
    writer.start()
    seen = set()
    try:
        i = 0
        for _ in range(400):
            before = writes
            subprocess.run([sys.argv[1], 'build', src, '-o', exe, '--emit-evidence', report], check=True)
            if writes == before: continue  # on a busy machine the writer may not have had its turn: that build shows nothing
            data = json.loads(report.read_text())
            digest = data['sources'][0]['sha256']
            assert digest in outputs, digest
            assert data['binary_sha256'] == hashlib.sha256(exe.read_bytes()).hexdigest()
            actual = subprocess.check_output([exe], text=True)
            assert actual == outputs[digest], (digest, actual)
            seen.add(digest)
            i += 1
            if i >= 16 and len(seen) == 2:
                break
        assert i >= 16, 'background writer did not run during the builds'
        assert seen == set(outputs), seen
    finally:
        stop.set()
        writer.join()
PY
