"""Runs each compiled Windows program in a folder (via PicoSoft by default, or wine) and compares what it prints. See run.sh."""
import concurrent.futures, os, pathlib, shutil, socket, subprocess, sys, tempfile

root, exes, jobs = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), int(sys.argv[3])
RUNNER = os.environ.get('CLACK_WIN_RUNNER', 'picosoft' if shutil.which('picosoft') else 'wine')
STDIN = {'runtime_rust': b'a' * 256}
# Windows's own words for what wine says shorter.
WORDS = {'File not found.': 'The system cannot find the file specified.', 'Path not found.': 'The system cannot find the path specified.',
         'Connection refused.': 'No connection could be made because the target machine actively refused it.'}

if RUNNER == 'picosoft':
    # Use the runner's actual C: drive, never the user's existing bottle or host tools.
    home = exes.parent / 'picosoft'
    os.environ.update(PICOSOFT_HOME=str(home), PICOSOFT_NO_UPDATE_CHECK='1')
    subprocess.run(['picosoft', 'bottle', 'create', 'default'], check=True, stdout=subprocess.DEVNULL)
    disk = home / 'bottles' / 'default' / 'drive_c'
    for folder in ('bin', 'usr/bin', 'windows'):
        (disk / folder).mkdir(parents=True, exist_ok=True)
        for tool in 'echo cat sleep env pwd true false'.split():
            shutil.copy(exes.parent / 'tools.exe', disk / folder / (tool + '.exe'))
    (disk / 'etc').mkdir(exist_ok=True)
    (disk / 'etc/hosts').write_text('127.0.0.1 localhost\n')
else:
    subprocess.run(['wine', 'cmd', '/c', 'exit'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)  # what wine starts first would keep our pipes
    disk = pathlib.Path(os.environ.get('WINEPREFIX', os.path.expanduser('~/.wine'))) / 'drive_c'
    for folder in ('bin', 'usr/bin', 'windows'):
        (disk / folder).mkdir(parents=True, exist_ok=True)
        for tool in 'echo cat sleep env pwd true false'.split(): shutil.copy(exes.parent / 'tools.exe', disk / folder / (tool + '.exe'))
    # To wine `/bin/echo` is a path of Linux; this container is thrown away.
    if os.environ.get('THROWN_AWAY'):
        for tool in 'echo cat sleep env pwd true false'.split(): shutil.copy(exes.parent / 'tools.exe', f'/usr/bin/{tool}.exe')
    (disk / 'etc').mkdir(exist_ok=True); (disk / 'etc/hosts').write_text('127.0.0.1 localhost\n')

def serve(folder):  # the server of test_http_send.sh; its two ports
    cert, key = folder / 'cert', folder / 'key'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:secp384r1', '-nodes', '-days', '1', '-subj', '/CN=127.0.0.1',
                    '-addext', 'subjectAltName=IP:127.0.0.1', '-keyout', str(key), '-out', str(cert)], check=True, stderr=subprocess.DEVNULL)
    server = subprocess.Popen([sys.executable, str(root / 'tests/trust/http_server.py'), str(cert), str(key)], stdout=subprocess.PIPE, text=True)
    return server, server.stdout.readline().split()

def loopback_port():
    # Each program binds its own listener. Sharing a fixed port races parallel runs.
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return str(s.getsockname()[1])

def one(exe):
    name = exe.stem.replace('+', '/')
    base = root / 'tests/trust' / name
    if name.startswith('windows/'): base = root / 'tests' / name
    own = pathlib.Path(str(base) + '.windows.txt')
    want = (own if own.exists() else pathlib.Path(str(base) + '.txt')).read_text()
    with tempfile.TemporaryDirectory(dir=disk) as folder:
        args = ['.', loopback_port()] if name.startswith(('tasks', 'runtime_clack')) else []
        server = None
        if name in ('http_send', 'windows/web'):
            server, args = serve(pathlib.Path(folder)); (pathlib.Path(folder) / 'run').mkdir(); args.append('run')
        if RUNNER == 'picosoft':
            cmd = ['picosoft', 'run', '--headless', '--cwd', folder, '-e', r'PATH=C:\bin;C:\windows\system32;C:\windows', str(exe), *args]
        else:
            cmd = ['wine', str(exe), *args]
        try: r = subprocess.run(cmd, cwd=folder, input=STDIN.get(name, b''), capture_output=True, timeout=240)
        except subprocess.TimeoutExpired: return name, '    took more than 240 s'
        finally:
            if server: server.kill(); server.wait()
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
print(f'{len(programs) - failed} of {len(programs)} programs print what they should on Windows ({RUNNER})')
if not programs: print('no program was run', file=sys.stderr)
sys.exit(failed > 0 or not programs)
