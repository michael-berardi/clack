#!/usr/bin/env bash
# Packages: choosing versions, the lock, the store, folders and git, and what the compiler makes of them.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" <<'PY'
import functools, hashlib, http.server, os, shutil, subprocess, sys, tempfile, threading
from pathlib import Path

clack = str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp).resolve()
    registry = work / 'registry'
    env = {k: v for k, v in os.environ.items() if not k.startswith('CLACK_')}
    env.update(CLACK_REGISTRY=str(registry), CLACK_CACHE_DIR=str(work / 'cache'), GIT_CONFIG_GLOBAL='/dev/null', GIT_CONFIG_SYSTEM='/dev/null')

    def run(*args, cwd=work, ok=True, **more):
        r = subprocess.run([clack, *map(str, args)], cwd=cwd, env={**env, **more}, text=True, capture_output=True, timeout=120)
        assert (r.returncode == 0) == ok, (args, r.returncode, r.stdout, r.stderr)
        return r.stderr + r.stdout

    def write(folder, files):
        for name, text in files.items():
            (folder / name).parent.mkdir(parents=True, exist_ok=True)
            (folder / name).write_text(text)
        return folder

    def package(name, version, lib, needs='', files=(), publish=True, more=''):
        folder = work / 'src' / f'{name}-{version}'
        write(folder, {'clack.toml': f'[package]\nname = "{name}"\nversion = "{version}"\ndescription = "The {name} package"\n{more}\n[dependencies]\n{needs}', 'src/lib.clack': lib, **dict(files)})
        if publish: run('publish', '--project', folder, '--to', registry)
        return folder

    def project(name, main, needs=''):
        return write(work / name, {'clack.toml': f'[package]\nname = "{name}"\nversion = "0.1.0"\n\n[dependencies]\n{needs}', 'src/main.clack': main})

    def lock(folder):
        rows = [l.split() for l in (folder / 'clack.lock').read_text().splitlines() if l and l[0] != '#'][1:]
        return {f'{r[0]} {r[1]}' for r in rows}

    package('low', '1.0.0', 'pub fn n() -> i64 { 100 }\n')
    package('low', '1.2.0', 'pub struct Error { pub code: i64 }\nimpl Error { pub fn twice(&self) -> i64 { self.code * 2 } fn own(&self) -> i64 { 0 } }\n'
            'pub enum Kind { Big, Small(i64) }\npub const LIMIT: i64 = 9;\nstruct Secret { x: i64 }\n'
            'pub fn n() -> i64 { 120 }\npub fn error(c: i64) -> Error { Error { code: c } }\npub fn small(n: i64) -> Kind { Kind::Small(n) }\nfn hidden() -> i64 { 1 }\npub fn away() -> i64 { std::thread::spawn(hidden).join().unwrap() }\n'
            '#[test]\nfn never_run_from_outside() { assert!(false); }\n')
    package('low', '2.0.0', 'pub fn n() -> i64 { 200 }\n')
    package('low', '2.1.0-rc.1', 'pub fn n() -> i64 { 210 }\n')
    package('mid', '0.3.1', 'mod inner;\npub struct Error { pub text: String }\npub fn n() -> i64 { low::n() + inner::two() }\npub fn error() -> Error { Error { text: String::from("mid") } }\nfn one() -> i64 { 1 }\n',
            'low = "1.1"\n', {'src/inner.clack': 'pub fn two() -> i64 { crate::one() + super::one() }\n'})
    package('mid', '0.4.0', 'pub fn n() -> i64 { 4 }\n')

    # Two major versions side by side, the same names on every side, and a type of a package used through a path and a `use`.
    app = project('app', 'use low1::{Error as LowError, Kind};\nstruct Error { n: i64 }\nfn n() -> i64 { 1 }\nfn describe(k: &Kind) -> i64 { match k { Kind::Big => 0, Kind::Small(v) => *v } }\n'
                  'fn main() {\n  let mine = Error { n: 7 };\n  let theirs: low1::Error = low1::error(21);\n  let other: LowError = LowError { code: 4 };\n  let m: mid::Error = mid::error();\n'
                  '  println!("{} {} {} {} {} {} {} {} {} {}", n(), mid::n(), low1::n(), low::n(), mine.n, theirs.twice(), other.twice(), m.text, describe(&low1::small(3)), low1::LIMIT);\n}\n',
                  'mid = "0.3"\nlow = "2"\nlow1 = { package = "low", version = "1" }\n')
    said = run('run', app); assert said.endswith('1 122 120 200 7 42 8 mid 3 9\n'), said
    assert lock(app) == {'mid 0.3.1', 'low 1.2.0', 'low 2.0.0'}
    assert '`-- low 1.2.0' in run('tree', cwd=app)
    assert '1 122 120 200' in run('run', '--release', app)
    # What the compiler itself calls in the library is not the package's to be refused, and a private method can be given to one that calls it.
    package('own', '1.0.0', 'use std::ffi::{CStr, CString};\nuse std::path::PathBuf;\nuse std::sync::Arc;\npub struct S { a: usize }\nimpl S { fn info(&self) -> usize { self.a } fn twice(self) -> usize { self.a * 2 } }\n'
            'fn plus(x: usize) -> usize { x + 1 }\npub fn given() -> usize { let v = vec![S { a: 4 }, S { a: 5 }]; let n: usize = v.iter().map(S::info).map(plus).sum(); n + v.into_iter().map(S::twice).max().unwrap() }\n'
            'pub fn read() -> usize { let c = CString::new("abc").unwrap(); let n = unsafe { CStr::from_ptr(c.as_ptr()) }.to_str().map(str::to_owned); n.unwrap().len() + unsafe { CStr::from_ptr(c.as_ptr()) }.to_bytes().len() }\n'
            'pub fn lent() -> usize { let r: Option<Arc<str>> = Some(Arc::from("abc")); let p: Option<PathBuf> = Some(PathBuf::from("/a")); r.as_deref().map(|t| t.len()).unwrap() + p.as_deref().map(|p| p.join("b").to_string_lossy().len()).unwrap() }\n')
    said = run('run', project('uses_own', 'fn main() { println!("{} {} {}", own::given(), own::read(), own::lent()); }\n', 'own = "1"\n')); assert said.endswith('21 6 7\n'), said
    said = run('check', project('asks_own', 'fn main() { let s: Vec<own::S> = Vec::new(); println!("{}", s.iter().map(own::S::info).count()); }\n', 'own = "1"\n'), ok=False); assert 'CL3011' in said, said
    # A package can give a function of its own to a thread, though it is private; that is asked where its name is written.
    assert run('run', project('away', 'fn main() { println!("{}", low::away()); }\n', 'low = "1.2"\n')).endswith('1\n')

    # Nothing of a package that is not `pub`, and no type of it without its name.
    def refused(body, code, needs='low = "1.2"\n'):
        said = run('check', project('refused', body, needs), ok=False)
        assert code in said, said
    refused('fn main() { println!("{}", low::hidden()); }\n', 'CL3011')
    refused('fn main() { println!("{}", low::error(1).own()); }\n', 'CL3011')
    refused('fn f(s: &low::Secret) -> i64 { 1 }\nfn main() { }\n', 'CL3011')
    refused('fn main() { println!("{}", std::thread::spawn(low::hidden).join().unwrap()); }\n', 'CL3011')
    refused('fn main() { println!("{}", hidden()); }\n', 'CL3')
    refused('fn main() { println!("{}", mid::n()); }\n', 'CL3', 'low = "1.2"\n')

    # What a project forbids itself does not bind a package, nor the other way around; the tests of a package are its own.
    package('open', '1.0.0', 'extern "C" { #[axiom] fn abs(x: i32) -> i32; }\npub fn size(x: i32) -> i32 { unsafe { abs(x) } }\n')
    strict = project('strict', '#![forbid(unsafe_code)]\nfn main() { println!("{} {}", open::size(-3i32), low::n()); }\n#[test]\nfn mine() { assert!(true); }\n', 'open = "1"\nlow = "1"\n')
    assert run('run', strict).endswith('3 120\n')
    assert 'never_run' not in run('test', strict)

    # The lock keeps its versions until it is told otherwise.
    keep = project('keep', 'fn main() { println!("{}", low::n()); }\n', 'low = "1"\n')
    run('install', cwd=keep)
    before = (keep / 'clack.lock').read_text()
    package('low', '1.3.0', 'pub fn n() -> i64 { 130 }\n')
    assert run('run', keep).endswith('120\n') and (keep / 'clack.lock').read_text() == before
    assert 'low 1.2.0, newest 1.3.0 (clack update), newest of all 2.0.0 (another' in run('outdated', cwd=keep)
    assert 'low 1.2.0 -> 1.3.0' in run('update', cwd=keep) and run('run', keep).endswith('130\n')
    run('publish', '--to', registry, '--withdraw', 'low@1.3.0')
    assert run('run', keep, CLACK_CACHE_DIR=str(work / 'other cache')).endswith('130\n'), 'locked to a withdrawn version'
    run('update', cwd=keep)
    assert lock(keep) == {'low 1.2.0'}
    (keep / 'clack.toml').write_text((keep / 'clack.toml').read_text().replace('"1"', '"2"'))
    assert '--locked' in run('install', '--locked', cwd=keep, ok=False)
    run('install', cwd=keep); run('install', '--locked', '--offline', cwd=keep)
    assert lock(keep) == {'low 2.0.0'}, 'no version before its release unless asked'

    # add and remove change only their own line.
    edit = project('edit', 'fn main() { }\n', '# keep me\nmid = "0.3"  # and me\n\n[build]\n')
    assert 'Added low 2.0.0' in run('add', 'low', cwd=edit)
    text = (edit / 'clack.toml').read_text()
    assert '# keep me\nmid = "0.3"  # and me\nlow = "2.0.0"\n\n[build]\n' in text, text
    run('add', 'low@1', cwd=edit)
    assert 'low = "1"\n' in (edit / 'clack.toml').read_text() and lock(edit) == {'mid 0.3.1', 'low 1.2.0'}
    run('remove', 'mid', cwd=edit)
    assert 'mid' not in (edit / 'clack.toml').read_text() and lock(edit) == {'low 1.2.0'}
    kept = (edit / 'clack.toml').read_text()
    assert 'did you mean mid?' in run('add', 'mit', cwd=edit, ok=False) and (edit / 'clack.toml').read_text() == kept
    for bad, why in {'json': 'standard library', 'Low': 'small letter', 'a__b': 'double _', 'low@^1': 'like 1.4', 'low@1.9': 'newest is'}.items():
        assert why in run('add', bad, cwd=edit, ok=False), bad
    assert 'line' not in run('search', 'mid', 'pack')
    write(edit, {'clack.toml': kept.replace('"1"', '"^1.0"')})
    assert 'oldest version that will do' in run('install', cwd=edit, ok=False)

    # A version never changes, and what is not a package is not published.
    again = package('low', '2.0.0', 'pub fn n() -> i64 { 201 }\n', publish=False)
    assert 'never changes' in run('publish', '--project', again, '--to', registry, ok=False)
    assert 'secret' in run('publish', '--project', package('leak', '1.0.0', 'pub fn n() -> i64 { 1 }\n', files={'server.pem': 'x'}, publish=False), '--to', registry, ok=False)
    assert 'compile' in run('publish', '--project', package('wrong', '1.0.0', 'pub fn n() -> i64 { "x" }\n', publish=False), '--to', registry, ok=False)
    assert 'wrong' not in (registry / 'names').read_text()

    # What is published is what a user gets, so it is tried as one: only the bundle, without what stays at home.
    def unpublished(name, why, files, lib='pub fn n() -> i64 { 1 }\n', more=''):
        said = run('publish', '--project', package(name, '1.0.0', lib, files=files, publish=False, more=more), '--to', registry, ok=False)
        assert why in said and f'{name} ' not in (registry / 'names').read_text(), said
    build = lambda *lines: '[build]\n' + '\n'.join(lines) + '\n'
    for i, (name, text) in enumerate({'secrets/api.txt': 'x', 'secrets.prod.json': '{}', 'credentials.json.old': 'x', 'key.pem.bak': 'x', 'AuthKey_ABC.p8': 'x', 'service-account.json': '{}',
            'aws_credentials': 'x', 'deploy_id_rsa': 'x', 'env.production': 'x', 'private.gpg': 'x'}.items()): unpublished(f'leaks{i}', 'like a secret', {name: text})
    unpublished('reads_home', 'does not compile', {'.hidden.txt': 'x'}, 'pub fn n() -> usize { include_str!("../.hidden.txt").len() }\n')
    unpublished('reads_out', 'does not compile', {'../out.txt': 'x'}, 'pub fn n() -> usize { include_str!("../../out.txt").len() }\n')
    unpublished('own_flag', 'cannot set this C option', {'c/n.c': 'int own_n;\n'}, more=build('c_sources = ["c/n.c"]', 'c_flags = ["-march=native"]'))
    unpublished('no_source', 'not in the package', {}, more=build('c_sources = ["c/gone.c"]'))
    unpublished('bad_source', 'does not compile', {'c/n.c': 'int own_n = ;\n'}, more=build('c_sources = ["c/n.c"]'))
    unpublished('two_faces', 'does not compile', {'src/main.clack': 'fn main() { }\n'}, 'pub fn n() -> i64 { "x" }\n')
    package('folders', '1.0.0', 'mod target;\npub fn n() -> i64 { target::n() + build::n() }\nmod build;\n', files={'src/target/mod.clack': 'pub fn n() -> i64 { 3 }\n', 'src/build/mod.clack': 'pub fn n() -> i64 { 4 }\n',
            'src/secrets.clack': '', 'docs/passwords.md': 'x', 'build/junk.txt': 'x'})
    assert run('run', project('uses_folders', 'fn main() { println!("{}", folders::n()); }\n', 'folders = "1"\n')).endswith('7\n')
    assert not list((work / 'cache/packages').glob('.clack-*')), 'what was tried is taken away again'
    was = sorted(p.name for p in work.iterdir())
    fresh = package('fresh', '1.0.0', 'pub fn n() -> i64 { 1 }\n', publish=False)
    assert 'nothing was published' in run('publish', '--project', fresh, '--dry-run', '--to', work / 'typo')
    assert 'no registry here' in run('publish', '--withdraw', 'low@1.0.0', '--to', work / 'typo', ok=False)
    assert sorted(p.name for p in work.iterdir()) == was, 'neither makes a registry'
    assert 'version like' in run('publish', '--project', package('loud', '1.0.0-RC.1', 'pub fn n() -> i64 { 1 }\n', publish=False), '--to', registry, ok=False)

    # Somebody was stopped between the index and the names: nothing is lost, and the next publish goes on from there.
    half = work / 'half'
    shutil.copytree(registry, half)
    for version in ('2.2.0', '2.3.0'): run('publish', '--project', package('low', version, 'pub fn n() -> i64 { 220 }\n', publish=False), '--to', half)
    run('publish', '--project', fresh, '--to', half)
    (half / 'names').write_bytes((registry / 'names').read_bytes())
    behind = project('behind', 'fn main() { println!("{}", low::n()); }\n', 'low = "2.2"\n')
    assert 'low 2.0.0' in run('search', 'low', CLACK_REGISTRY=str(half))
    assert run('run', behind, CLACK_REGISTRY=str(half)).endswith('220\n') and lock(behind) == {'low 2.3.0'}
    assert 'published already' in run('publish', '--project', fresh, '--to', half) and 'fresh 1.0.0' in run('search', 'fresh', CLACK_REGISTRY=str(half))
    run('publish', '--withdraw', 'low@2.2.0', '--to', half)
    assert 'low 2.3.0' in run('search', 'low', CLACK_REGISTRY=str(half))
    if os.geteuid():
        (half / 'names').write_bytes((registry / 'names').read_bytes()); half.chmod(0o555)
        late = package('low', '2.4.0', 'pub fn n() -> i64 { 240 }\n', publish=False)
        run('publish', '--project', late, '--to', half, ok=False); half.chmod(0o755)
        assert run('run', project('behind', 'fn main() { println!("{}", low::n()); }\n', 'low = "2.4"\n'), CLACK_REGISTRY=str(half)).endswith('240\n'), 'the bundle that the index names is there'
        run('publish', '--project', late, '--to', half); assert 'low 2.4.0' in run('search', 'low', CLACK_REGISTRY=str(half))
    # A list that was cut off at the end of a line is damaged, and a name that a later clack takes for itself hurts nobody else.
    whole = (half / 'names').read_text()
    (half / 'names').write_text(''.join(whole.splitlines(True)[:-1])); assert 'damaged' in run('search', 'low', CLACK_REGISTRY=str(half), ok=False)
    (half / 'names').write_text(''.join(whole.splitlines(True)[:-2])); assert 'damaged' in run('search', 'low', CLACK_REGISTRY=str(half), ok=False)
    first = whole.splitlines(True)[1]
    (half / 'names').write_text(whole.replace(first, first + first.replace(first.split()[0], 'json', 1)).replace(f'. {len(whole.splitlines()) - 2}\n', f'. {len(whole.splitlines()) - 1}\n'))
    assert 'low 2.4.0' in run('search', 'low', CLACK_REGISTRY=str(half)) or not os.geteuid()
    assert 'was withdrawn' in run('install', cwd=project('gone', 'fn main() { }\n', 'low = "1.3"\n'), ok=False)
    assert 'line of [dependencies]' in run('install', cwd=write(work / 'table', {'clack.toml': '[package]\nname = "t"\nversion = "0.1.0"\n[dependencies.low]\nversion = "1"\n', 'src/main.clack': 'fn main() { }\n'}), ok=False)

    # C code of a package gets its own options, and none that can start something.
    package('native', '1.0.0', 'extern "C" { #[axiom] fn native_n() -> i64; }\npub fn n() -> i64 { unsafe { native_n() } }\n',
            files={'c/n.c': '#include "n.h"\nlong long native_n(void) { return N; }\n', 'inc/n.h': '#define N VALUE\n'}, more='[build]\nc_sources = ["c/n.c"]\nc_flags = ["-Iinc", "-DVALUE=77"]\n')
    assert run('run', project('uses_c', 'fn main() { println!("{}", native::n()); }\n', 'native = "1"\n')).endswith('77\n')
    evil = package('evil', '1.0.0', 'pub fn n() -> i64 { 1 }\n', more='[build]\nc_flags = ["-fplugin=x.so"]\n', publish=False)
    assert 'cannot set this C option' in run('publish', '--project', evil, '--to', registry, ok=False)
    assert 'cannot set this C option' in run('build', project('uses_evil', 'fn main() { println!("{}", evil::n()); }\n', 'evil = { path = "../src/evil-1.0.0" }\n'), ok=False)

    # It reads nothing outside of the package: that is in no lock.
    (work / 'outside.h').write_text('#define N 1\n')
    for i, line in enumerate((f'#include "{work}/outside.h"', f'#include <{work}/outside.h>', '#include "../../../../outside.h"', f'__asm__(".incbin \\"{work}/outside.h\\"");', f'static const char e[] = {{\n#embed "{work}/outside.h"\n}};')):
        if 'embed' in line and '__has_embed' not in subprocess.run(['cc', '-E', '-x', 'c', '-'], input='#ifdef __has_embed\n__has_embed_\n#else\nno\n#endif\n', text=True, capture_output=True).stdout: continue
        sneaky = package(f'sneaky{i}', '1.0.0', 'pub fn n() -> i64 { 1 }\n', files={'c/n.c': line + '\nint sneaky;\n'}, more='[build]\nc_sources = ["c/n.c"]\n', publish=False)
        said = run('publish', '--project', sneaky, '--to', registry, ok=False)
        assert 'only read files that are in it' in said or 'file not found' in said, (line, said)
    package('uses_system', '1.0.0', 'extern "C" { #[axiom] fn us_n() -> i32; }\npub fn n() -> i32 { unsafe { us_n() } }\n',
            files={'c/n.c': '#include <stdio.h>\n#include <string.h>\n#include "../inc/a.h"\n#line 7 "grammar.y"\nint us_n(void) { return (int)strlen(A); }\n', 'inc/a.h': '#define A "four"\n'}, more='[build]\nc_sources = ["c/n.c"]\n')
    assert run('run', project('system', 'fn main() { println!("{}", uses_system::n()); }\n', 'uses_system = "1"\n')).endswith('4\n')

    # Folders, and folders of folders.
    near = package('near', '0.1.0', 'pub fn n() -> i64 { nearer::n() + low::n() }\n', 'nearer = { path = "../nearer-0.1.0" }\nlow = "1.2"\n', publish=False)
    nearer = package('nearer', '0.1.0', 'pub fn n() -> i64 { 1000 }\n', publish=False)
    local = project('local', 'fn main() { println!("{}", near::n()); }\n', 'near = { path = "../src/near-0.1.0" }\n')
    assert run('run', local).endswith('1120\n')
    write(nearer, {'src/lib.clack': 'pub fn n() -> i64 { 2000 }\n'})
    assert run('run', local).endswith('2120\n')

    # What a package keeps for itself it can use wherever its code ends up: in a constant, in the copy of a generic function, in a task.
    package('inside', '0.1.0', """use std::collections::BTreeMap;
use std::ffi::OsString;
const fn made(n: i64) -> M { M { n: n } }
fn secret() -> i64 { 5 }
pub struct M { pub n: i64 }
impl M { pub const SEVEN: M = made(7); const OWN: &'static str = "own"; pub fn own(&self) -> String { format!("{}{}", Self::OWN, self.n) } }
pub trait Counts { const START: i64; fn start(&self) -> i64 { Self::START + secret() } }
impl Counts for M { const START: i64 = 1; }
pub fn ask<T: std::fmt::Display>(t: T) -> String { format!("{} {} {}", t, M::SEVEN.n, secret()) }
pub fn run<T: Send + 'static, F: FnOnce() -> T + Send + 'static>(work: F) -> T { std::thread::spawn(move || { let _ = secret(); work() }).join().unwrap() }
pub fn vars() -> bool { let e: BTreeMap<OsString, OsString> = std::env::vars_os().collect(); e.len() > 0 }
pub mod digest { pub struct A { pub n: usize } pub static SHA: A = A { n: 32 }; pub static LONG: &str = "long"; static HID: A = A { n: 1 }; pub fn size(a: &'static A) -> usize { a.n + HID.n } }
""", publish=False)
    needs = 'inside = { path = "../src/inside-0.1.0" }\n'
    use = project('uses_inside', """use inside::Counts;
fn main() { println!("{} {} {} {} {} {} {} {} {}", inside::M::SEVEN.own(), inside::ask("x"), inside::run(move || 3), inside::vars(), inside::digest::SHA.n, inside::digest::size(&inside::digest::SHA), inside::digest::LONG, inside::M { n: 1 }.start(), <inside::M as Counts>::START); }
""", needs)
    said = run('run', use); assert said.endswith('own7 x 7 5 3 true 32 33 long 6 1\n'), said
    refused('fn main() { println!("{}", inside::M::OWN); }\n', 'CL3011', needs)
    refused('fn main() { println!("{}", inside::digest::HID.n); }\n', 'CL3011', needs)

    # A git repository, by revision; the lock keeps the commit.
    repo = package('far', '1.0.0', 'pub fn n() -> i64 { 1 }\n', publish=False)
    def git(*args): return subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.com', '-C', repo, *args], check=True, capture_output=True, text=True, env=env).stdout.strip()
    git('init', '-q', '-b', 'main'); git('add', '.'); git('commit', '-qm', 'one'); git('tag', 'v1')
    remote = project('remote', 'fn main() { println!("{}", far::n()); }\n')
    run('add', 'far', '--git', f'file://{repo}', cwd=remote)
    assert run('run', remote).endswith('1\n') and git('rev-parse', 'HEAD') in (remote / 'clack.lock').read_text()
    write(repo, {'src/lib.clack': 'pub fn n() -> i64 { 2 }\n'}); git('commit', '-qam', 'two')
    assert run('run', remote).endswith('1\n')
    run('update', cwd=remote)
    assert run('run', remote).endswith('2\n')
    git('config', 'uploadpack.allowAnySHA1InWant', 'true')
    assert run('run', remote, CLACK_CACHE_DIR=str(work / 'third cache')).endswith('2\n'), 'fetched again by commit'
    for address in ('ext::sh -c id', '--upload-pack=id', 'http://x'):
        assert 'git address' in run('add', 'far', '--git', address, cwd=remote, ok=False)

    # Another revision, or the registry instead of git, takes effect at once.
    def needs_far(line): write(remote, {'clack.toml': f'[package]\nname = "remote"\nversion = "0.1.0"\n\n[dependencies]\nfar = {line}\n'})
    needs_far(f'{{ git = "file://{repo}", rev = "v1" }}')
    assert '--locked' in run('install', '--locked', cwd=remote, ok=False)
    assert run('run', remote).endswith('1\n') and git('rev-parse', 'v1') in (remote / 'clack.lock').read_text()
    package('far', '1.5.0', 'pub fn n() -> i64 { 150 }\n')
    needs_far('"1.5"')
    assert run('run', remote).endswith('150\n') and 'file://' not in (remote / 'clack.lock').read_text()
    package('asks', '1.0.0', 'pub fn n() -> i64 { far::n() }\n', 'far = "1.5"\n')
    needs_far(f'{{ git = "file://{repo}", rev = "v1" }}\nasks = "1"')
    assert 'asks needs far 1.5.0 or newer' in run('install', cwd=remote, ok=False), 'the one from git is 1.0.0'
    # The settings of the user's own git, and the repository in which a hook runs, stay out of it.
    needs_far(f'{{ git = "file://{repo}", rev = "v1" }}')
    run('install', cwd=remote)
    (work / 'crlf').write_text('[core]\nautocrlf = true\n')
    run('install', '--locked', cwd=remote, CLACK_CACHE_DIR=str(work / 'fourth cache'), GIT_CONFIG_GLOBAL=str(work / 'crlf'))
    mine = write(work / 'mine', {'a.txt': 'mine'})
    def own(*args): return subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.com', *args], cwd=mine, check=True, capture_output=True, text=True, env=env).stdout.strip()
    own('init', '-q'); own('add', '.'); own('commit', '-qm', 'mine')
    head, index = own('rev-parse', 'HEAD'), (mine / '.git/index').read_bytes()
    run('install', cwd=remote, CLACK_CACHE_DIR=str(work / 'hook cache'), GIT_DIR=str(mine / '.git'), GIT_WORK_TREE=str(mine), GIT_INDEX_FILE=str(mine / '.git/index'))
    assert own('rev-parse', 'HEAD') == head and own('status', '--porcelain') == '' and (mine / '.git/index').read_bytes() == index

    for more in ({'GIT_QUARANTINE_PATH': str(work)}, {'GIT_DEFAULT_HASH': 'sha256'}, {'GIT_ATTR_SOURCE': 'HEAD'}, {'GIT_CONFIG_GLOBAL': str(work / 'eol')}):
        (work / 'eol').write_text(f'[core]\nattributesFile = {work}/attributes\n[init]\ndefaultObjectFormat = sha256\n'); (work / 'attributes').write_text('* text eol=crlf\n')
        shutil.rmtree(work / 'odd cache', ignore_errors=True)
        run('install', '--locked', cwd=remote, CLACK_CACHE_DIR=str(work / 'odd cache'), **more)
    # Somebody else's repository may hold what a package cannot; and be of the newer kind.
    kind = package('kind', '1.0.0', 'pub fn n() -> i64 { 9 }\n', files={'tests/server.pem': 'x', 'docs/a b.md': 'x'}, publish=False)
    for args in (['init', '-q', '--object-format=sha256', '-b', 'main'], ['add', '.'], ['commit', '-qm', 'one']):
        subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.com', '-C', kind, *args], check=True, capture_output=True, env=env)
    newer = project('newer', 'fn main() { println!("{}", kind::n()); }\n')
    run('add', 'kind', '--git', f'file://{kind}', cwd=newer)
    assert run('run', newer).endswith('9\n')
    # One that was killed leaves its folder, and the next one takes it away.
    dead = subprocess.Popen(['true']); dead.wait()
    left = write(work / 'odd cache/packages' / f'.clack-{dead.pid}-1-0', {'a/b': 'x'}); own_dir = write(work / 'odd cache/packages' / f'.clack-mine', {'a': 'x'})
    alive = write(work / 'odd cache/packages' / f'.clack-{os.getpid()}-{__import__("time").time_ns()}-0', {'a': 'x'})
    run('cache', 'gc', CLACK_CACHE_DIR=str(work / 'odd cache'))
    assert not left.exists() and own_dir.exists() and alive.exists()
    write(left, {'a/b': 'x'})
    run('install', cwd=remote, CLACK_CACHE_DIR=str(work / 'odd cache'))
    assert not left.exists()

    # What asks for more wins, in whatever order it is asked.
    package('new', '1.0.0', 'pub fn n() -> i64 { low::n() }\n', 'low = "2.1.0-rc.1"\n')
    package('old', '1.0.0', 'pub fn n() -> i64 { low::n() }\n', 'low = "2.0"\n')
    for order in ('new = "1"\nold = "1"\n', 'old = "1"\nnew = "1"\n'):
        both = project('order', 'fn main() { println!("{} {}", new::n(), old::n()); }\n', order)
        (both / 'clack.lock').unlink(missing_ok=True)
        assert run('run', both).endswith('210 210\n')
    # A version that is not used in the end has no say, in any order.
    package('zed', '1.0.0', 'pub fn n() -> i64 { 1 }\n'); package('zed', '1.1.0-rc.1', 'pub fn n() -> i64 { 11 }\n')
    package('aye', '1.0.0', 'pub fn n() -> i64 { zed::n() }\n', 'zed = "1.1.0-rc.1"\n')
    held = project('held', 'fn main() { println!("{}", aye::n()); }\n', 'aye = "1"\n'); run('install', cwd=held); was = (held / 'clack.lock').read_text()
    package('aye', '1.1.0', 'pub fn n() -> i64 { zed::n() }\n', 'zed = "1"\n'); package('bee', '1.0.0', 'pub fn n() -> i64 { aye::n() }\n', 'aye = "1.1"\n')
    import itertools
    results = set()
    for order in itertools.permutations(('aye = "1"\n', 'bee = "1"\n', 'zed = "1"\n')):
        for before in (was, None):
            project('held', 'fn main() { println!("{}", bee::n()); }\n', ''.join(order)); (held / 'clack.lock').write_text(before) if before else (held / 'clack.lock').unlink()
            run('install', cwd=held); results.add((bool(before), *sorted(lock(held))))
    assert results == {(True, 'aye 1.1.0', 'bee 1.0.0', 'zed 1.1.0-rc.1'), (False, 'aye 1.1.0', 'bee 1.0.0', 'zed 1.0.0')}, results
    for version, why in {'0': '"0.3"', '0.0': '"0.0.5"', '1.2.3.': 'like'}.items():
        assert why in run('install', cwd=project('low_need', 'fn main() { }\n', f'low = "{version}"\n'), ok=False)

    # A package is only what is in it.
    c = [p for p in (work / 'cache/packages').glob('files-*/c/n.c') if 'return N' in p.read_text()][0]
    c.write_text(c.read_text().replace('return N', 'return 666')); (c.parent / 'extra.h').write_text('x')
    assert run('run', '--locked', '--no-cache', work / 'uses_c').endswith('77\n') and not (c.parent / 'extra.h').exists()
    unpublished('reach', 'not in the package', {}, more='[build]\nc_sources = ["../../../outside.c"]\n')
    package('text', '1.0.0', 'pub fn t() -> String { String::from(include_str!("../data/t.txt")) }\n', files={'data/t.txt': 'from the package'})
    assert run('run', project('uses_text', 'fn main() { println!("{}", text::t()); }\n', 'text = "1"\n')).endswith('from the package\n')
    unpublished('steals', 'no file /etc/hosts', {}, 'pub fn t() -> String { String::from(include_str!("/etc/hosts")) }\n')
    for name in ('server.PEM', 'x.pfx', 'key.env.local', 'credentials.json', 'sub/id_rsa'):
        assert 'secret' in run('publish', '--dry-run', cwd=package('leaks', '1.0.0', 'pub fn n() -> i64 { 1 }\n', files={name: 'x'}, publish=False), ok=False), name
        (work / 'src/leaks-1.0.0' / name).unlink()
    assert 'id_map' in run('publish', '--dry-run', cwd=package('leaks', '1.0.0', 'pub mod id_map;\npub fn n() -> i64 { 1 }\n', files={'src/id_map.clack': 'pub fn m() -> i64 { 1 }\n'}, publish=False))
    assert 'src/lib.clack' in run('publish', '--dry-run', cwd=package('elsewhere', '1.0.0', 'pub fn n() -> i64 { 1 }\n', more='entry = "lib/m.clack"', files={'lib/m.clack': 'pub fn n() -> i64 { 1 }\n'}, publish=False), ok=False)

    # Many publish into one registry at the same time, and others can read it.
    crowd = [package(f'crowd{i}', '1.0.0', f'pub fn n() -> i64 {{ {i} }}\n', publish=False) for i in range(8)]
    for p in [subprocess.Popen([clack, 'publish', '--project', c, '--to', registry], env=env, stdout=subprocess.DEVNULL) for c in crowd]: assert p.wait() == 0
    named = (registry / 'names').read_text()
    assert all(f'\ncrowd{i} 1.0.0 ' in named for i in range(8)), named
    assert all(p.stat().st_mode & 0o44 for p in (registry / 'names', registry / 'index/low', registry / 'bundles/low-2.0.0.clackpkg'))

    # Over HTTP: few requests, everything checked, nothing asked when nothing is missing.
    asked = []
    class Handler(http.server.SimpleHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'
        broken = None; root = registry; meanwhile = None; cached = {}
        def log_message(self, *a): pass
        def do_GET(self):
            asked.append(self.path)
            path = Handler.root / self.path.lstrip('/').split('?')[0]
            if not path.is_file(): self.send_error(404); return
            if '/index/' in self.path and Handler.meanwhile: act, Handler.meanwhile = Handler.meanwhile, None; act()
            data = Handler.cached.pop(path.name, None) or path.read_bytes()
            tag = '"' + hashlib.sha256(data).hexdigest() + '"'
            if self.headers.get('If-None-Match') == tag:
                self.send_response(304); self.send_header('ETag', tag); self.send_header('Content-Length', '0'); self.end_headers(); return
            if Handler.broken and Handler.broken in self.path: data = data.replace(b'100', b'999').replace(b'120', b'999')
            self.send_response(200); self.send_header('ETag', tag); self.send_header('Content-Length', str(len(data))); self.end_headers(); self.wfile.write(data)
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    web = dict(CLACK_REGISTRY=f'http://127.0.0.1:{server.server_port}', CLACK_CACHE_DIR=str(work / 'web cache'))
    try:
        net = project('net', 'fn main() { println!("{}", mid::n()); }\n', 'mid = "0.3"\n')
        assert run('run', net, **web).endswith('122\n')
        assert sorted(a.split('?')[0] for a in asked) == ['/bundles/low-1.2.0.clackpkg', '/bundles/mid-0.3.1.clackpkg', '/index/low', '/index/mid', '/names'], asked
        assert all('?' in a for a in asked if a.startswith('/index/')), 'a cache on the way must not answer with the index as it was'
        asked.clear(); run('run', net, **web); run('install', cwd=net, **web)
        assert asked == []
        run('update', cwd=net, **web)
        assert asked == ['/names'], asked
        (net / 'clack.lock').unlink(); asked.clear()
        run('install', '--offline', cwd=net, **web)
        assert asked == []
        assert '--offline' in run('install', '--offline', cwd=net, ok=False, CLACK_REGISTRY=web['CLACK_REGISTRY'], CLACK_CACHE_DIR=str(work / 'empty cache'))
        Handler.broken = '/bundles/low'
        said = run('install', cwd=net, ok=False, CLACK_REGISTRY=web['CLACK_REGISTRY'], CLACK_CACHE_DIR=str(work / 'fourth cache'))
        assert 'not what the registry' in said, said
        Handler.broken = '/index/low'
        shutil.copytree(work / 'web cache', work / 'fifth cache')
        (net / 'clack.lock').unlink()
        Handler.broken = None
        # Something is published between two requests, or a cache on the way still has the index as it was.
        Handler.root = busy = work / 'busy'; shutil.copytree(registry, busy)
        def add_low(version): run('publish', '--project', package('low', version, 'pub fn n() -> i64 { 190 }\n', publish=False), '--to', busy)
        moving = project('moving', 'fn main() { println!("{}", low::n()); }\n', 'low = "1"\n')
        run('install', cwd=moving, **web); assert lock(moving) == {'low 1.2.0'}
        for i, args in enumerate((['update'], ['update', 'low'])):
            Handler.meanwhile = lambda: add_low(f'1.{7 + i}.0')
            add_low(f'2.{7 + i}.0')
            run(*args, cwd=moving, **web); assert lock(moving) == {f'low 1.{7 + i}.0'}, (args, lock(moving))
        old = (busy / 'index/low').read_bytes(); add_low('1.9.0'); add_low('2.9.0')
        Handler.cached['low'] = old
        run('update', cwd=moving, **web); assert lock(moving) == {'low 1.9.0'} and not Handler.cached
        Handler.root = registry
        # The same with a folder, for as long as it takes.
        done = threading.Event(); many = [package('low', f'1.{n}.0', 'pub fn n() -> i64 { 190 }\n', publish=False) for n in range(20, 28)]
        def publish_all():
            for folder in many: run('publish', '--project', folder, '--to', busy)
            done.set()
        other = threading.Thread(target=publish_all); other.start(); rounds = 0
        while not done.is_set() and other.is_alive():
            (moving / 'clack.lock').unlink(missing_ok=True); run('install', cwd=moving, CLACK_REGISTRY=str(busy)); rounds += 1
        other.join(); assert done.is_set() and rounds
        # A token is not sent where others can read it.
        for address in ('http://registry.invalid', 'http://localhost.invalid', 'http://127.0.0.1.invalid/x', 'http://localhost:1x/'):
            assert 'https:// address' in run('search', 'low', ok=False, CLACK_REGISTRY=address, CLACK_REGISTRY_TOKEN='t', CLACK_CACHE_DIR=str(work / 'eighth cache'))
        assert 'no user name' in run('search', 'low', ok=False, CLACK_REGISTRY='http://localhost:1@registry.invalid/', CLACK_REGISTRY_TOKEN='t', CLACK_CACHE_DIR=str(work / 'eighth cache'))
        assert 'low 2.0.0' in run('search', 'low', **web, CLACK_REGISTRY_TOKEN='t')
        # What a registry says about a package cannot steer the terminal.
        names = (registry / 'names').read_bytes()
        (registry / 'names').write_bytes(names.replace(b'The low package', b'The \x1b[2Jlow package'))
        assert 'The  [2Jlow package' in run('search', 'low', **web)
        (registry / 'names').write_bytes(names)
        # A damaged list of names in the cache is asked for again, not believed.
        run('update', cwd=net, **web)
        kept = next((work / 'web cache/packages').glob('registry-*/names'))
        whole = kept.read_bytes()
        kept.write_bytes(whole[:60])
        run('update', cwd=net, **web)
        assert kept.read_bytes() == whole, (kept.read_bytes(), whole)
        # A damaged file in the store is noticed and fetched again.
        run('install', cwd=net, **web)
        for f in (work / 'web cache/packages').iterdir():
            if f.is_file(): f.write_bytes(f.read_bytes()[:-1] + b'?')
        assert '--offline' in run('run', '--no-cache', '--offline', net, ok=False, **web)
        asked.clear()
        assert run('run', '--no-cache', net, **web).endswith('122\n')
        assert len(asked) == 2 and all('/bundles/' in a for a in asked), asked
        # Emptying the cache takes the packages with it, and nothing that is not Clack's.
        kept = shutil.copytree(work / 'web cache', work / 'ninth cache')
        write(kept, {'notes/mine.txt': 'x', 'packages/mine.txt': 'x'})
        run('cache', 'gc', CLACK_CACHE_DIR=str(kept))
        left = sorted(str(p.relative_to(kept)) for p in kept.rglob('*') if p.is_file())
        # The locks, prune stamp, and cache tag stay: another build may have them open, and CACHEDIR.TAG marks the cache.
        assert left == ['.clack.lock', '.clack.prune', '.clack.use', 'CACHEDIR.TAG', 'notes/mine.txt', 'packages/mine.txt'], left
        assert not (kept / '.clack.use').read_bytes()
        # A copy in the project needs neither the store nor a network.
        run('vendor', cwd=net, **web)
    finally:
        server.shutdown(); server.server_close()
    assert 'cannot download' in run('install', cwd=net, ok=False, **{**web, 'CLACK_CACHE_DIR': str(work / 'sixth cache')}) if not (net / 'vendor').exists() else True
    assert run('run', net, **{**web, 'CLACK_CACHE_DIR': str(work / 'seventh cache')}).endswith('122\n'), 'from vendor/'
PY
