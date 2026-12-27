#!/usr/bin/env bash
# Cache accounting, manual limits and automatic pruning, in isolated caches.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import fcntl, json, os, subprocess, sys, tempfile, time
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp).resolve()
    default = home / '.cache/clack/cas'
    tag = (b'Signature: 8a477f597d28d172789f06886806bc55\n'
           b'# This file is a cache directory tag created by Clack.\n')

    def run(cache, *args, cap=0, ok=True):
        env = dict(os.environ, HOME=str(home), CLACK_CACHE_MAX_BYTES=str(cap))
        env.pop('CLACK_CACHE_DIR', None)
        if cache: env['CLACK_CACHE_DIR'] = str(cache)
        r = subprocess.run([sys.argv[1], *args], env=env, capture_output=True, text=True, timeout=30)
        assert (r.returncode == 0) == ok, (args, r.returncode, r.stdout, r.stderr)
        return r.stdout.strip()

    def stats(cache, *args):
        return json.loads(run(cache, 'cache', *(args or ('stats',)), '--json'))

    def entry(cache, name, size, age=0):
        p = cache / name
        p.parent.mkdir(parents=True, exist_ok=True)
        with p.open('wb') as f: f.truncate(size)
        t = time.time() - age
        os.utime(p, (t, t))
        return p

    snippet = 'println!("cache");'
    assert run(None, '-e', snippet) == 'cache'
    assert (default.parent / 'CACHEDIR.TAG').read_bytes() == tag
    assert (default / 'CACHEDIR.TAG').read_bytes() == tag
    cache = home / 'custom/cas'
    source = home / 'a.cl'
    source.write_text('fn main() { println!("check"); }\n')
    run(cache, 'check', source)
    assert (cache / 'CACHEDIR.TAG').read_bytes() == tag
    assert not (cache.parent / 'CACHEDIR.TAG').exists()
    assert run(cache, '-e', snippet) == 'cache'
    assert (cache / 'eval').is_dir() and (cache / 'check').is_dir()
    assert stats(cache, 'gc')['entry_count'] == 0
    assert not (cache / 'eval').exists() and not (cache / 'check').exists()
    print('ok   CACHEDIR.TAG in default parent and CAS, custom CAS only')

    # Cache-specific names only. Neither a nested marker nor links are artifacts.
    entries = ['eval/e-' + 'a'*64 + '.clack', 'check/' + 'b'*64,
               'lsp/library-0.10.2.cl', 'lsp/packages/demo/src/lib.cl']
    for i, name in enumerate(entries, 1): entry(cache, name, 1000*i)
    markers = ['.clack.lock', '.clack.use', '.clack.prune', 'CACHEDIR.TAG']
    for name in markers: entry(cache / 'lsp/packages/demo', name, 10)
    entry(cache, '.clack.prune', 1)
    entry(cache, 'notes', 50)
    (cache / 'eval' / ('e-' + 'c'*64 + '.clack')).symlink_to(cache / 'notes')
    (cache / 'lsp/packages/link').symlink_to(default, target_is_directory=True)
    before = stats(cache)
    assert (before['entry_count'], before['total_bytes']) == (4, 10000), before
    after = stats(cache, 'gc')
    assert (after['removed'], after['entry_count'], after['total_bytes']) == (4, 0, 0), after
    assert all(not (cache / n).exists() for n in entries)
    assert all((d / n).is_file() for n in markers for d in [cache, cache / 'lsp/packages/demo'])
    assert (cache / 'notes').exists() and (cache / 'lsp/packages/link').is_symlink()
    assert stats(default)['entry_count'] > 0
    print('ok   eval/check/lsp stats and gc, metadata and symlinks preserved')

    gc = home / 'gc'
    day = 86400
    def seed():
        return [entry(gc, name, 10240, age) for name, age in zip(entries, [10*day, 2*day, 180, 0])]
    a, b, c, fresh = seed()
    assert stats(gc, 'gc', '--older-than', '7d')['removed'] == 1 and not a.exists() and b.exists()
    assert stats(gc, 'gc', '--older-than=24h')['removed'] == 1 and not b.exists() and c.exists()
    assert stats(gc, 'gc', '--older-than', '1s')['removed'] == 1 and not c.exists() and fresh.exists()
    seed()
    assert stats(gc, 'gc', '--max-size', '20K')['total_bytes'] == 20480
    assert not a.exists() and not b.exists() and c.exists() and fresh.exists()
    assert stats(gc, 'gc', '--max-size=0')['removed'] == 1 and fresh.exists()
    seed()
    assert stats(gc, 'gc', '--max-size', '2GB', '--older-than', '30m')['removed'] == 2
    seed()
    assert stats(gc, 'gc', '--max-size', '10240', '--older-than', '3600s')['removed'] == 3
    assert stats(gc, 'gc', '--max-size', '512M')['removed'] == 0
    for flag, value in [('--max-size', '1Z'), ('--max-size', '-1'), ('--max-size', '9223372036854775807G'),
                        ('--older-than', 'foo'), ('--older-than', '9999999999999999999999d')]:
        run(gc, 'cache', 'gc', flag, value, ok=False)
    run(gc, 'cache', 'stats', '--max-size', '1G', ok=False)
    assert fresh.exists() and stats(gc, 'gc')['removed'] == 1
    print('ok   oldest first, size and age limits, combined limits and 60-second guard')

    auto = home / 'auto'
    stamp = auto / '.clack.prune'
    def evaluate(cap): assert run(auto, '-e', snippet, cap=cap) == 'cache'
    evaluate(0)
    base = stats(auto)['total_bytes']
    # Adapt to different native linkers. Sparse fixtures cost almost no disk space.
    unit = max(1048576, 4*base)
    old = [entry(auto, 'bin-' + str(i)*64, unit, 1000 - 50*i) for i in range(4)]
    recent = entry(auto, 'check/' + 'f'*64, unit, 120)
    evaluate(0)
    assert not stamp.exists() and old[0].exists()
    cap = 4*unit
    evaluate(cap)
    assert stamp.exists() and [p.exists() for p in old] == [False, False, False, True]
    assert stats(auto)['total_bytes'] <= 3*cap//4 and recent.exists()
    extra = entry(auto, 'sum-' + 'e'*64, 4*unit, 3600)
    evaluate(cap)
    assert extra.exists(), 'ignored the 15-minute throttle'
    os.utime(stamp, (1, 1))
    with stamp.open('r+') as f:
        fcntl.flock(f, fcntl.LOCK_EX)
        evaluate(cap)
        assert extra.exists(), 'ignored the non-blocking prune lock'
    evaluate(cap)
    assert not extra.exists() and recent.exists()
    print('ok   automatic 75% target, 10-minute guard, disable, throttle and non-blocking flock')

    # What every build uses is not old, however long ago it was made: a hit refreshes it, and pruning takes the rest.
    hot = home / 'hot'
    out = home / 'hot-out'
    run(hot, 'build', source, '-o', out)
    run(hot, 'check', source)
    kept = [p for p in hot.rglob('*') if p.is_file() and not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG']
    for p in kept: os.utime(p, (1000, 1000))
    idle = entry(hot, 'bin-' + '9'*64, 1000, 7*day)
    run(hot, 'build', source, '-o', out)
    run(hot, 'check', source)
    old_left = [str(p.relative_to(hot)) for p in kept if p.name.split('-')[0] in ('bin', 'sum', 'src') or p.suffix in ('.a', '.lib') or p.parent.name == 'check'
                if p.stat().st_mtime < time.time() - 3600]
    assert not old_left, old_left
    assert stats(hot, 'gc', '--older-than', '1d')['removed'] == 1 and not idle.exists()
    before = {p: p.stat().st_mtime_ns for p in kept}
    run(hot, 'build', source, '-o', out)
    assert before == {p: p.stat().st_mtime_ns for p in kept}, 'a warm build wrote to the cache'
    print('ok   what is used stays, at most one timestamp an hour')

    # A live build can still need old files. Automatic GC must neither unlink nor wait,
    # and lock contention must not stamp .clack.prune and silence the next uncontended build.
    os.utime(stamp, (1, 1))
    with (auto / '.clack.use').open('r+') as f:
        fcntl.lockf(f, fcntl.LOCK_SH)
        evaluate(1)
        assert old[-1].exists()
    run(auto, 'build', source, '-o', home / 'out', cap=1)
    assert not old[-1].exists() and recent.exists()
    fresh_auto = home / 'auto-contended'
    fresh_auto.mkdir()
    contended_old = entry(fresh_auto, 'bin-' + '7'*64, 2*1024*1024, 3600)
    use_lock = fresh_auto / '.clack.use'
    use_lock.write_bytes(b'')
    with use_lock.open('r+') as f:
        fcntl.lockf(f, fcntl.LOCK_SH)
        assert run(fresh_auto, '-e', 'println!("contended")', cap=1000) == 'contended'
        assert contended_old.exists()
    assert run(fresh_auto, '-e', 'println!("uncontended")', cap=1000) == 'uncontended'
    assert not contended_old.exists()
    print('ok   active builds take priority and lock contention does not silence auto-GC')

    # Bug #4: warm build refreshes rt-* (even with CLACK_LINKER=system and backdated dir) and warm test refreshes tst-*/tsl-*.
    hot_rt = home / 'hot-rt'
    out_rt = home / 'hot-rt-out'
    env_sys = dict(os.environ, HOME=str(home), CLACK_CACHE_DIR=str(hot_rt), CLACK_CACHE_MAX_BYTES='0', CLACK_LINKER='system')
    subprocess.run([sys.argv[1], 'build', str(source), '-o', str(out_rt)], env=env_sys, check=True, capture_output=True)
    rt_dirs = list(hot_rt.glob('rt-*'))
    assert rt_dirs, 'expected rt-* under CLACK_LINKER=system'
    old_t = time.time() - 2*day
    for p in list(hot_rt.rglob('*')):
        if not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG':
            os.utime(p, (old_t, old_t))
    subprocess.run([sys.argv[1], 'build', str(source), '-o', str(out_rt)], env=env_sys, check=True, capture_output=True)
    res_rt = stats(hot_rt, 'gc', '--older-than', '1d')
    assert res_rt['removed'] == 0 and all(d.is_dir() for d in rt_dirs), (res_rt, rt_dirs)

    hot_test = home / 'hot-test'
    tsrc = home / 't.cl'
    tsrc.write_text('#[test] fn one() { assert_eq!(1 + 1, 2); }\n')
    run(hot_test, 'test', tsrc)
    tst_files = list(hot_test.glob('tst-*')) + list(hot_test.glob('tsl-*'))
    assert len(tst_files) == 2, tst_files
    for p in list(hot_test.rglob('*')):
        if not p.name.startswith('.clack') and p.name != 'CACHEDIR.TAG':
            os.utime(p, (old_t, old_t))
    out_t = run(hot_test, 'test', tsrc)
    assert 'unchanged' in out_t, out_t
    stats(hot_test, 'gc', '--older-than', '1d')
    assert all(p.is_file() for p in tst_files), [p.exists() for p in tst_files]
    assert 'unchanged' in run(hot_test, 'test', tsrc)
    print('ok   warm build refreshes rt-* and warm test refreshes tst-*/tsl-*')

    # Bug #1 (atomic wasm-* directory entry) and Bug #7 (dead scratch dirs + empty subdir pruning).
    dirty = home / 'dirty'
    wasm_dir = dirty / ('wasm-' + 'a'*64)
    entry(dirty, f'{wasm_dir.name}/clack_wasm.h', 8000, 3*day)
    entry(dirty, f'{wasm_dir.name}/clack_rt.h', 4000, 2*day)
    entry(dirty, f'{wasm_dir.name}/sys/wait.h', 200, 2*day)
    entry(dirty, f'{wasm_dir.name}/clack_rt.o', 20000, 2*day)
    s = stats(dirty)
    assert (s['entry_count'], s['total_bytes']) == (1, 32200), s
    # Partial-budget eviction must remove the whole wasm-* dir atomically, never just clack_wasm.h.
    after_wasm = stats(dirty, 'gc', '--max-size', '25000')
    assert after_wasm['removed'] == 1 and not wasm_dir.exists(), after_wasm

    dead_pid_proc = subprocess.Popen(['true']); dead_pid_proc.wait()
    dead_dir = dirty / f'.clack-{dead_pid_proc.pid}-1000000000-0'
    entry(dirty, f'{dead_dir.name}/big.bin', 5*1024*1024, 10*day)
    alive_dir = dirty / f'.clack-{os.getpid()}-{time.time_ns()}-0'
    entry(dirty, f'{alive_dir.name}/live.bin', 1024, 0)
    own_dir = dirty / '.clack-mine'
    entry(dirty, f'{own_dir.name}/keep.bin', 1024, 10*day)
    st_dead = stats(dirty)
    assert (st_dead['entry_count'], st_dead['total_bytes']) == (1, 5*1024*1024), st_dead
    gc_dead = stats(dirty, 'gc', '--max-size', '1K')
    assert gc_dead['removed'] == 1 and not dead_dir.exists() and alive_dir.exists() and own_dir.exists(), gc_dead
    entry(dirty, f'{dead_dir.name}/big.bin', 5*1024*1024, 10*day)
    gc_dead_age = stats(dirty, 'gc', '--older-than', '1d')
    assert gc_dead_age['removed'] == 1 and not dead_dir.exists(), gc_dead_age

    empty_check = home / 'empty-subdirs'
    for rel in ['eval/e-' + '1'*64 + '.clack', 'check/' + '2'*64,
                'lsp/packages/p/src/lib.cl', 'packages/files-' + '3'*64 + '/a.cl',
                'wasm-' + '4'*64 + '/sys/wait.h']:
        entry(empty_check, rel, 4096, 2*day)
    gc_empty = stats(empty_check, 'gc', '--older-than', '1d')
    assert gc_empty['entry_count'] == 0, gc_empty
    leftover_dirs = [p for p in empty_check.rglob('*') if p.is_dir()]
    assert not leftover_dirs, leftover_dirs
    print('ok   atomic wasm-* eviction, dead scratch dir GC/stats, and empty subdir cleanup')
PY
