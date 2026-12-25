"""Inside the place that has wine: runs each program in a folder and compares what it prints. See run.sh."""
import concurrent.futures, os, pathlib, shutil, subprocess, sys, tempfile

root, exes, jobs = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), int(sys.argv[3])
STDIN = {'runtime_rust': b'a' * 256}
# Windows's own words for what wine says shorter.
WORDS = {'File not found.': 'The system cannot find the file specified.', 'Path not found.': 'The system cannot find the path specified.',
         'Connection refused.': 'No connection could be made because the target machine actively refused it.'}

subprocess.run(['wine', 'cmd', '/c', 'exit'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)  # what wine starts first would keep our pipes
disk = pathlib.Path(os.environ.get('WINEPREFIX', os.path.expanduser('~/.wine'))) / 'drive_c'
for folder in ('bin', 'usr/bin', 'windows'):
    (disk / folder).mkdir(parents=True, exist_ok=True)
    for tool in 'echo cat sleep env pwd true false'.split(): shutil.copy(exes.parent / 'tools.exe', disk / folder / (tool + '.exe'))
# To wine `/bin/echo` is a path of Linux; this container is thrown away.
if os.environ.get('THROWN_AWAY'):
    for tool in 'echo cat sleep env pwd true false'.split(): shutil.copy(exes.parent / 'tools.exe', f'/usr/bin/{tool}.exe')
(disk / 'etc').mkdir(exist_ok=True); (disk / 'etc/hosts').write_text('127.0.0.1 localhost\n')

def one(exe):
    name = exe.stem.replace('+', '/')
    base = root / 'tests/trust' / name
    if not base.with_suffix('.cl').exists(): base = root / 'tests/windows' / name.split('/')[-1]
    own = pathlib.Path(str(base) + '.windows.txt')
    want = (own if own.exists() else pathlib.Path(str(base) + '.txt')).read_text()
    with tempfile.TemporaryDirectory(dir=disk) as folder:
        args = ['.', '47123'] if name.startswith(('tasks', 'runtime_clack')) else []
        try: r = subprocess.run(['wine', str(exe), *args], cwd=folder, input=STDIN.get(name, b''), capture_output=True, timeout=240)
        except subprocess.TimeoutExpired: return name, '    took more than 240 s'
    out, err = r.stdout.decode('utf-8', 'replace'), r.stderr.decode('utf-8', 'replace')
    for short, long in WORDS.items(): out = out.replace(short, long)
    if out == want or out + err == want: return name, None
    if os.environ.get('UPDATE'): (exes / (exe.stem + '.new')).write_text(out)
    got, lines = out.splitlines(), want.splitlines()
    bad = [f'    line {i + 1}: {w!r}\n      here: {g!r}' for i, (w, g) in enumerate(zip(lines, got)) if w != g][:8]
    if len(got) != len(lines): bad.append(f'    {len(got)} lines instead of {len(lines)}; code {r.returncode}; ' + err[-600:])
    return name, '\n'.join(bad) or '    the last line has another end'

programs, failed = sorted(exes.glob('*.exe')), 0
with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
    for name, bad in pool.map(one, programs):
        if bad: failed += 1; print(f'FAIL {name}\n{bad}', flush=True)
print(f'{len(programs) - failed} of {len(programs)} programs print what they should on Windows')
sys.exit(failed > 0)
