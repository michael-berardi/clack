#!/usr/bin/env bash
# Regressions for include_str! literal validation/error propagation, long CLACK_CACHE_DIR paths,
# LSP library materialization & fail-closed cache handling, clack -e trailing comments,
# clack_cas_used symlink/hardlink protection, answered() runtime-ref validation, and atomic tree eviction.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

clack = sys.argv[1]

with tempfile.TemporaryDirectory(prefix='clack-audit-reg.') as tmp:
    work = Path(tmp).resolve()
    cache = work / 'cache'

    def run(*args, cache_dir=cache, ok=True, input_bytes=None, cwd=None, extra_env=None):
        env = dict(os.environ, CLACK_CACHE_DIR=str(cache_dir), CLACK_CACHE_MAX_BYTES='0')
        if extra_env:
            env.update(extra_env)
        r = subprocess.run([clack, *args], env=env, input=input_bytes, cwd=cwd, capture_output=True, timeout=30)
        if ok is not None:
            assert (r.returncode == 0) == ok, (args, r.returncode, r.stdout, r.stderr)
        return r

    def rpc(msg):
        body = json.dumps(msg).encode()
        return f'Content-Length: {len(body)}\r\n\r\n'.encode() + body

    def parse_lsp_messages(raw):
        msgs = []
        i = 0
        while i < len(raw):
            hdr_end = raw.find(b'\r\n\r\n', i)
            if hdr_end < 0:
                break
            hdr = raw[i:hdr_end].decode('ascii', errors='replace')
            clen = None
            for line in hdr.split('\r\n'):
                if line.lower().startswith('content-length:'):
                    clen = int(line.split(':', 1)[1].strip())
            assert clen is not None, hdr
            body_start = hdr_end + 4
            body_end = body_start + clen
            msgs.append(json.loads(raw[body_start:body_end].decode()))
            i = body_end
        return msgs

    # Bug #3: include_str! requires a string literal and returns err_val() on errors (no cascading CL3009).
    inc = work / 'inc'
    inc.mkdir()
    (inc / 'p').write_text('SECRET_FROM_FILE_NAMED_P\n')
    (inc / 'ok.txt').write_text('hello-inc')

    bad_ident = inc / 'ident.cl'
    bad_ident.write_text('fn main() { let p = "ok.txt"; let s = include_str!(p); println!("{}", s.len()); }\n')
    r = run('check', '--json', str(bad_ident), ok=False)
    diags = json.loads(r.stdout.decode())
    errs = [d for d in diags.get('diagnostics', []) if d.get('level') == 'error']
    assert len(errs) == 1, errs
    assert 'include_str! requires a literal path' in errs[0]['message'], errs
    assert 'CL3009' not in r.stdout.decode() and 'CL3009' not in r.stderr.decode()
    assert 'SECRET_FROM_FILE_NAMED_P' not in run('run', str(bad_ident), ok=False).stdout.decode()

    bad_missing = inc / 'missing.cl'
    bad_missing.write_text('fn main() { let s = include_str!("does_not_exist.txt"); println!("{}", s.len()); }\n')
    r2 = run('check', '--json', str(bad_missing), ok=False)
    diags2 = json.loads(r2.stdout.decode())
    errs2 = [d for d in diags2.get('diagnostics', []) if d.get('level') == 'error']
    assert len(errs2) == 1, errs2
    assert 'cannot include' in errs2[0]['message'], errs2
    assert 'CL3009' not in r2.stdout.decode() and 'CL3009' not in r2.stderr.decode()

    bad_arity = inc / 'arity.cl'
    bad_arity.write_text('fn main() { let s = include_str!("ok.txt", "extra"); println!("{}", s.len()); }\n')
    r3 = run('check', '--json', str(bad_arity), ok=False)
    errs3 = [d for d in json.loads(r3.stdout.decode()).get('diagnostics', []) if d.get('level') == 'error']
    assert len(errs3) == 1 and 'include_str! requires a literal path' in errs3[0]['message'], errs3

    good_inc = inc / 'good.cl'
    good_inc.write_text('fn main() { let s = include_str!("ok.txt"); println!("{}", s); }\n')
    assert run('run', str(good_inc)).stdout.decode().strip() == 'hello-inc'
    print('ok   include_str! literal validation and error propagation')

    # Bug #5: CLACK_CACHE_DIR >= 512 bytes works uniformly across eval, run, test, build, check, cache, and lsp.
    long_cache = work / 'c'
    while len(str(long_cache)) < 540:
        long_cache = long_cache / ('segment_' + 'x' * 50)
    assert len(str(long_cache)) >= 540
    prog = work / 'prog.cl'
    prog.write_text('fn main() { println!("long-cache"); }\n#[test] fn ok_t() { assert_eq!(2 + 2, 4); }\n')
    assert run('-e', 'println!("eval-long")', cache_dir=long_cache).stdout.decode().strip() == 'eval-long'
    assert run('run', str(prog), cache_dir=long_cache).stdout.decode().strip() == 'long-cache'
    assert '1 passed; 0 failed' in run('test', str(prog), cache_dir=long_cache).stdout.decode()
    run('build', str(prog), '-o', str(work / 'prog-bin'), cache_dir=long_cache)
    run('check', str(prog), cache_dir=long_cache)
    st = json.loads(run('cache', 'stats', '--json', cache_dir=long_cache).stdout.decode())
    assert st['root_dir'] == str(long_cache) and st['entry_count'] > 0, st

    # Real LSP library materialization (textDocument/definition on a stdlib method).
    lsp_src_dir = work / 'lsp_proj'
    lsp_src_dir.mkdir()
    lsp_file = lsp_src_dir / 'main.cl'
    lsp_text = 'fn main() { let mut v: Vec<i64> = Vec::new(); v.push(1); }\n'
    lsp_file.write_text(lsp_text)
    lsp_uri = 'file://' + str(lsp_file)
    push_col = lsp_text.index('push')

    def lsp_def(cache_dir, cwd=None):
        payload = (
            rpc({'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {'processId': None, 'rootUri': 'file://' + str(lsp_src_dir), 'capabilities': {}}}) +
            rpc({'jsonrpc': '2.0', 'method': 'initialized', 'params': {}}) +
            rpc({'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {'textDocument': {'uri': lsp_uri, 'languageId': 'clack', 'version': 1, 'text': lsp_text}}}) +
            rpc({'jsonrpc': '2.0', 'id': 2, 'method': 'textDocument/definition', 'params': {'textDocument': {'uri': lsp_uri}, 'position': {'line': 0, 'character': push_col}}}) +
            rpc({'jsonrpc': '2.0', 'id': 3, 'method': 'shutdown', 'params': None}) +
            rpc({'jsonrpc': '2.0', 'method': 'exit', 'params': None})
        )
        r = run('lsp', cache_dir=cache_dir, input_bytes=payload, cwd=cwd)
        msgs = parse_lsp_messages(r.stdout)
        by_id = {m['id']: m for m in msgs if 'id' in m}
        assert 1 in by_id and 'capabilities' in by_id[1]['result'], msgs
        assert 2 in by_id and by_id[2].get('result'), msgs
        return by_id[2]['result']

    # (a1) Real >512-byte CLACK_CACHE_DIR materializes library-<version>.cl under <long_cache>/lsp/.
    def_540 = lsp_def(long_cache)
    uri_540 = def_540['uri']
    assert uri_540.startswith('file://' + str(long_cache) + '/lsp/library-') and uri_540.endswith('.cl'), def_540
    lib_path_540 = Path(uri_540[7:])
    assert lib_path_540.is_file() and 'fn push' in lib_path_540.read_text(), lib_path_540

    # (a2) Real >1024-byte CLACK_CACHE_DIR: materializes where OS PATH_MAX permits, otherwise fails closed without cwd debris.
    long_cache_1024 = long_cache
    while len(str(long_cache_1024)) < 1060:
        long_cache_1024 = long_cache_1024 / ('seg_' + 'y' * 50)
    assert len(str(long_cache_1024)) >= 1060
    os_allows_1024 = True
    try:
        long_cache_1024.mkdir(parents=True, exist_ok=True)
    except OSError:
        os_allows_1024 = False
    empty_cwd = work / 'empty_cwd'
    empty_cwd.mkdir()
    def_1024 = lsp_def(long_cache_1024, cwd=empty_cwd)
    assert list(empty_cwd.iterdir()) == [], list(empty_cwd.iterdir())
    assert not def_1024['uri'].startswith('file:///packages/'), def_1024
    if os_allows_1024:
        assert def_1024['uri'].startswith('file://' + str(long_cache_1024) + '/lsp/library-'), def_1024
        lib_1024 = Path(def_1024['uri'][7:])
        assert lib_1024.is_file() and 'fn push' in lib_1024.read_text(), lib_1024

    # (a3) Oversized (>= 4096-byte) and unavailable (regular file) CLACK_CACHE_DIR fail closed with zero cwd temp files.
    oversized_cache = '/' + '/'.join(['z' * 60] * 70)
    assert len(oversized_cache) > 4100
    def_over = lsp_def(oversized_cache, cwd=empty_cwd)
    assert list(empty_cwd.iterdir()) == [], list(empty_cwd.iterdir())
    assert def_over['uri'] == 'file://clack/library.cl', def_over

    not_a_dir = work / 'not_a_dir'
    not_a_dir.write_text('blocking file\n')
    def_unavail = lsp_def(not_a_dir, cwd=empty_cwd)
    assert list(empty_cwd.iterdir()) == [], list(empty_cwd.iterdir())
    assert def_unavail['uri'] == 'file://clack/library.cl', def_unavail
    print('ok   LSP library materialization (>512/>1024-byte cache) and fail-closed on oversized/unavailable cache dir')

    # Bug #6: clack -e with a trailing // comment does not comment out the synthetic semicolon.
    run('-e', 'let x = 1; x // trailing comment')
    assert run('-e', 'let x = 2 + 2; println!("{}", x) // trailing').stdout.decode().strip() == '4'
    run('-e', '// only a comment')
    print('ok   clack -e trailing // comments preserve synthetic semicolon')

    # Security regressions: clack_cas_used hardlink/symlink protection, answered() runtime-ref validation,
    # and atomic ENTRY_TREE eviction refusal on symlink/protected entries.
    sec_cache = work / 'sec_cache'
    sec_prog = work / 'sec_prog.cl'
    sec_prog.write_text('fn main() { println!("sec-ok"); }\n#[test] fn sec_t() { assert_eq!(3 + 4, 7); }\n')
    sec_bin = work / 'sec_bin'
    sys_env = {'CLACK_LINKER': 'system'}
    run('build', str(sec_prog), '-o', str(sec_bin), cache_dir=sec_cache, extra_env=sys_env)
    build_src_files = list(sec_cache.glob('src-*'))
    assert len(build_src_files) == 1, build_src_files
    assert '1 passed; 0 failed' in run('test', str(sec_prog), cache_dir=sec_cache, extra_env=sys_env).stdout.decode()

    tst_files = list(sec_cache.glob('tst-*'))
    tsl_files = list(sec_cache.glob('tsl-*'))
    src_files = build_src_files
    rt_dirs = [p for p in sec_cache.glob('rt-*') if p.is_dir()]
    assert len(tst_files) == 1 and len(tsl_files) == 1 and len(src_files) >= 1 and len(rt_dirs) >= 1, (
        tst_files, tsl_files, src_files, rt_dirs
    )
    rt_dir = rt_dirs[0]
    rt_libs = list(rt_dir.glob('libclack_*.a'))
    assert len(rt_libs) == 1, rt_libs
    rt_lib = rt_libs[0]

    old_t = time.time() - 3 * 86400
    ext = work / 'ext_victims'
    ext.mkdir()

    # (c1) Multiply hardlinked files (st_nlink > 1) must NOT have mtime mutated by clack_cas_used().
    victims = {}
    for label, target in [('tst', tst_files[0]), ('tsl', tsl_files[0]), ('rt', rt_lib)]:
        v = ext / f'victim_{label}'
        shutil.copy2(target, v)
        target.unlink()
        os.link(v, target)
        os.utime(v, (old_t, old_t))
        assert os.stat(target).st_nlink == 2
        victims[label] = v

    assert '1 passed; 0 failed' in run('test', str(sec_prog), cache_dir=sec_cache, extra_env=sys_env).stdout.decode()
    run('build', str(sec_prog), '-o', str(sec_bin), cache_dir=sec_cache, extra_env=sys_env)
    for label, v in victims.items():
        got_m = os.stat(v).st_mtime
        assert abs(got_m - old_t) < 5, f'hardlinked {label} was touched: {got_m} vs {old_t}'

    # Restore single-link files for next subtests.
    for label, target in [('tst', tst_files[0]), ('tsl', tsl_files[0]), ('rt', rt_lib)]:
        data = victims[label].read_bytes()
        target.unlink()
        target.write_bytes(data)

    # (c2) Symlinked parent dir (rt-*) must NOT be traversed by clack_cas_used().
    ext_rt_dir = ext / 'ext_rt_dir'
    shutil.copytree(rt_dir, ext_rt_dir)
    ext_rt_lib = ext_rt_dir / rt_lib.name
    os.utime(ext_rt_lib, (old_t, old_t))
    shutil.rmtree(rt_dir)
    os.symlink(ext_rt_dir, rt_dir)
    run('build', str(sec_prog), '-o', str(sec_bin), cache_dir=sec_cache, extra_env=sys_env)
    assert abs(os.stat(ext_rt_lib).st_mtime - old_t) < 5, 'symlinked rt-* parent dir was traversed by clack_cas_used'
    rt_dir.unlink()
    shutil.copytree(ext_rt_dir, rt_dir)

    # (c3) Symlinked CLACK_CACHE_DIR root must NOT be traversed by clack_cas_used().
    os.utime(tst_files[0], (old_t, old_t))
    os.utime(tsl_files[0], (old_t, old_t))
    cache_symlink = work / 'sec_cache_link'
    os.symlink(sec_cache, cache_symlink)
    assert '1 passed; 0 failed' in run('test', str(sec_prog), cache_dir=cache_symlink, extra_env=sys_env).stdout.decode()
    assert abs(os.stat(tst_files[0]).st_mtime - old_t) < 5, 'symlinked cache root refreshed tst-*'
    assert abs(os.stat(tsl_files[0]).st_mtime - old_t) < 5, 'symlinked cache root refreshed tsl-*'

    # (c4) Strict validation of runtime refs in answered(): tampered `r ` ref is rejected and never touches outside files.
    outside_a = ext / 'outside.a'
    outside_a.write_bytes(b'outside')
    os.utime(outside_a, (old_t, old_t))
    for sf in src_files:
        orig = sf.read_text()
        sf.write_text(orig + 'r rt-../ext_victims/outside.a\n')
    run('build', str(sec_prog), '-o', str(sec_bin), cache_dir=sec_cache, extra_env=sys_env)
    assert abs(os.stat(outside_a).st_mtime - old_t) < 5, 'tampered r ref touched external file'
    for sf in src_files:
        assert 'outside.a' not in sf.read_text(), 'tampered src-* was not replaced'

    # (c5) Atomic ENTRY_TREE eviction: trees containing a symlink or protected file are refused atomically (zero partial deletion).
    tree_cache = work / 'tree_cache'
    tree_cache.mkdir()
    outside_keep = ext / 'keep.txt'
    outside_keep.write_text('do-not-touch\n')

    sym_tree = tree_cache / '.clack-99999999-1-1'
    sym_tree.mkdir()
    (sym_tree / 'a.dat').write_bytes(b'A' * 4096)
    (sym_tree / 'b.dat').write_bytes(b'B' * 4096)
    os.symlink(outside_keep, sym_tree / 'evil_link')

    prot_tree = tree_cache / '.clack-99999999-1-2'
    prot_tree.mkdir()
    (prot_tree / 'a.dat').write_bytes(b'P' * 4096)
    (prot_tree / 'CACHEDIR.TAG').write_text('Signature: 8a477f597d28d172789f06886806bc55\n')

    wasm_sym_tree = tree_cache / ('wasm-' + 'a' * 64)
    (wasm_sym_tree / 'sys').mkdir(parents=True)
    (wasm_sym_tree / 'clack_rt.o').write_bytes(b'W' * 4096)
    os.symlink(outside_keep, wasm_sym_tree / 'sys' / 'evil.h')

    clean_tree = tree_cache / '.clack-99999999-1-3'
    clean_tree.mkdir()
    (clean_tree / 'c.dat').write_bytes(b'C' * 4096)

    for p in list(tree_cache.rglob('*')) + [sym_tree, prot_tree, wasm_sym_tree, clean_tree]:
        if not p.is_symlink():
            os.utime(p, (old_t, old_t))

    run('cache', 'gc', '--max-size', '1', '--json', cache_dir=tree_cache)
    run('cache', 'gc', '--older-than', '1d', '--json', cache_dir=tree_cache)
    run('cache', 'gc', cache_dir=tree_cache)

    assert not clean_tree.exists(), 'clean dead scratch tree should have been evicted'
    assert (sym_tree / 'a.dat').is_file() and (sym_tree / 'b.dat').is_file() and (sym_tree / 'evil_link').is_symlink()
    assert (prot_tree / 'a.dat').is_file() and (prot_tree / 'CACHEDIR.TAG').is_file()
    assert (wasm_sym_tree / 'clack_rt.o').is_file() and (wasm_sym_tree / 'sys' / 'evil.h').is_symlink()
    assert outside_keep.read_text() == 'do-not-touch\n'
    print('ok   clack_cas_used hardlink/symlink protection, runtime-ref validation, and atomic tree eviction')
PY
