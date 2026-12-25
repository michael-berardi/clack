#!/usr/bin/env bash
# packages/ is the registry that Clack asks when no other is named. It holds what library/ holds, byte for byte, and can be used.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" "$root" <<'PY'
import os, subprocess, sys, tempfile
from pathlib import Path

clack, root = str(Path(sys.argv[1]).resolve()), Path(sys.argv[2])
own, ours = root / 'packages', sorted(p.name for p in (root / 'library').iterdir() if (p / 'clack.toml').is_file())
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp).resolve()
    env = {k: v for k, v in os.environ.items() if not k.startswith('CLACK_')} | {'CLACK_CACHE_DIR': str(work / 'cache')}

    def run(*args, registry):
        r = subprocess.run([clack, *map(str, args)], cwd=work, env=env | {'CLACK_REGISTRY': str(registry)}, text=True, capture_output=True, timeout=120)
        assert r.returncode == 0, (args, r.stdout, r.stderr)
        return r.stdout

    listed = [l.split()[0] for l in (own / 'names').read_text().splitlines()[1:-1]]
    assert listed == ours, f'packages/names lists {listed}, library/ has {ours}: clack publish --to packages'
    if sys.platform != 'darwin':  # what is of the Mac says so
        settings = {n: (root / 'library' / n / 'clack.toml').read_text() for n in ours}
        for name in [n for n in ours if 'macos_c_sources' in settings[n] and '\nc_sources' not in settings[n] and 'linux_c_sources' not in settings[n]]:
            ours.remove(name)
            run('new', name + '_app', registry=own)
            run('add', name, '--project', work / (name + '_app'), registry=own)
            r = subprocess.run([clack, 'build', str(work / (name + '_app'))], cwd=work, env=env | {'CLACK_REGISTRY': str(own)}, text=True, capture_output=True, timeout=120)
            assert r.returncode and f'{name} needs macOS' in r.stderr, r.stderr
    fresh = work / 'fresh'
    fresh.mkdir()
    for name in ours:
        run('publish', '--project', root / 'library' / name, '--to', fresh, registry=fresh)
    for made in (fresh / 'bundles').iterdir():
        there = own / 'bundles' / made.name
        assert there.is_file() and there.read_bytes() == made.read_bytes(), f'{made.name} is not what library/ holds: a changed package needs a new version, published with clack publish --to packages'
    print('ok   every package of library/ is published as it is')

    run('new', 'app', registry=own)
    run('add', *ours, '--project', work / 'app', registry=own)
    assert 'Hello' in run('run', work / 'app', registry=own)
    print('ok   all of them can be added to one project, which then builds and runs')
PY
