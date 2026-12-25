"""Inside the place that has wine: runs each program in a folder and compares what it prints. See run.sh."""
import concurrent.futures, os, pathlib, subprocess, sys, tempfile

root, exes, jobs = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), int(sys.argv[3])
STDIN = {'runtime_rust': b'a' * 256}

def one(exe):
    name = exe.stem.replace('+', '/')
    base = root / 'tests/trust' / name
    if not base.with_suffix('.cl').exists(): base = root / 'tests/windows' / name.split('/')[-1]
    own = pathlib.Path(str(base) + '.windows.txt')
    want = (own if own.exists() else pathlib.Path(str(base) + '.txt')).read_bytes()
    with tempfile.TemporaryDirectory() as folder:
        try: r = subprocess.run(['wine', str(exe)], cwd=folder, input=STDIN.get(name, b''), capture_output=True, timeout=120)
        except subprocess.TimeoutExpired: return name, 'took more than 120 s'
    if r.stdout == want or r.stdout + r.stderr == want: return name, None
    got = r.stdout.decode('utf-8', 'replace').splitlines(); lines = want.decode('utf-8', 'replace').splitlines()
    bad = [f'    line {i + 1}: {w!r}\n      here: {g!r}' for i, (w, g) in enumerate(zip(lines, got)) if w != g][:8]
    if len(got) != len(lines): bad.append(f'    {len(got)} lines instead of {len(lines)}; code {r.returncode}; ' + r.stderr.decode('utf-8', 'replace')[-600:])
    return name, '\n'.join(bad) or 'the last line has another end'

subprocess.run(['wine', 'cmd', '/c', 'exit'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)  # what wine starts first would keep our pipes
programs, failed = sorted(exes.glob('*.exe')), 0
with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
    for name, bad in pool.map(one, programs):
        if bad: failed += 1; print(f'FAIL {name}\n{bad}', flush=True)
print(f'{len(programs) - failed} of {len(programs)} programs print what they should on Windows')
sys.exit(failed > 0)
