#!/usr/bin/env bash
# The library's methods and functions: one table in compiler/codegen_c.c says how many arguments each takes. Nothing the library has is
# missing there, it agrees with the C functions behind it, and every entry is enforced, by the type checker and, where that does not know
# the type, by the borrow checker. A method of the program's own with any of those names is its own on its type, and changes nothing about
# the library's (a method named `iter_mut` broke every `v.iter_mut()`).
root=$(cd "$(dirname "$0")/../.." && pwd)
python3 - "${CLACK:-${1:-$root/build/clack}}" "$root" <<'PY'
import collections, glob, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
clack, root = os.path.abspath(sys.argv[1]), sys.argv[2]
src = open(f'{root}/compiler/codegen_c.c', encoding='utf-8').read(); bad = 0
tmp = tempfile.TemporaryDirectory(prefix='clack-args.'); env = dict(os.environ, CLACK_CACHE_DIR=f'{tmp.name}/cache')
def say(ok, what, more=''):
    global bad
    print(('ok  ' if ok else 'FAIL'), what, more if not ok else ''); bad |= not ok
def run(cmd, name, text):
    path = f'{tmp.name}/{name}.cl'; open(path, 'w').write(text)
    r = subprocess.run([clack, cmd, path], capture_output=True, text=True, env=env); return r.returncode, r.stdout, r.stderr
# ---- the table, and what the library has
part = src[src.index('library_takes[]={'):]; part = part[:part.index('\n};')]
takes = collections.defaultdict(dict)
for of, names in re.findall(r'\{"([\w:]+)",((?:\s*"[^"]*")+)\}', part):
    for entry in ''.join(re.findall(r'"([^"]*)"', names)).split():
        name, count = entry.split(':'); least, _, most = count.partition('-'); takes[of][name] = (int(least), int(most or least))
part = src[src.index('builtins[]={'):src.index('#undef RT\n')]; have = {}
for m in re.finditer(r'RT\((\w+),(\w+),"[^"]*"\)|MATH_(?:FN|PRED)\((\w+)\)|FS_WRITE\((\w+),(\w+)\)|\{"([^"]+)","([^"]*)","[^"]+",(\w+)\}', part):
    a, b, math, fs, rt, name, symbol, abi = m.groups()
    if a: have[f'{a}::{b}'] = (f'clack_{a}_{b}', 'DIRECT')
    elif math: have[f'math::{math}'] = (math, 'MATH')
    elif fs: have[f'fs::{fs}'] = (f'clack_fs_{rt}', 'WRITE_OUT')
    elif not name.endswith('__'): have[name] = (symbol, abi)  # those are written by the compiler alone
functions = {of + n: c for of, t in takes.items() if '::' in of for n, c in t.items()}
extra = {'String::with_capacity', 'Vec::new', 'Vec::with_capacity', 'Map::new', 'Map::with_capacity'}  # made in place, without a function of their own
say(len(have) > 150 and set(have) | extra == set(functions), f'the table has all {len(functions)} functions of the library and no others', str(set(have) ^ set(functions) ^ extra))
text = re.sub(r'/\*.*?\*/', '', '\n'.join(open(f, encoding='utf-8').read() for f in glob.glob(f'{root}/runtime/**/*.[ch]', recursive=True)), flags=re.S)
wrong = []; seen = 0
for name, (symbol, abi) in have.items():
    m = re.search(r'\b%s\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*[;{]' % re.escape(symbol), text)
    if not symbol or abi in ('MATH', 'RUN', 'SPAWN', 'RUN_TIMEOUT', 'EXIT_PROC', 'TASK') or not m: continue
    inside = re.sub(r'\([^()]*\)', '', m.group(1)).strip()
    count = 0 if inside in ('', 'void') else len(inside.split(','))
    count -= {'READ_OUT': 2, 'PAIR_OUT': 2, 'WRITE_OUT': 1, 'ENV_OUT': 1, 'PARSE_OUT': 1, 'FLAG_OUT': 1, 'BYTES': 1}.get(abi, 0); seen += 1
    if functions[name] != (count, count): wrong.append((name, functions[name], count))
say(seen > 120 and not wrong, f'{seen} of them agree with the C function behind them', str(wrong))
methods = {of: t for of, t in takes.items() if '::' not in of}; names = sorted({n for t in methods.values() for n in t})
handled = set()
for of, fn in (('Vec', 'container_method'), ('String', 'string_method'), ('Json', 'json_method')):
    body = src[re.search(r'static Value %s\([^;{]*\{' % fn, src).end():]; body = body[:body.index('\n}\n')]
    handled |= {(fn, n) for n in re.findall(r'\bn,"(\w+)"', body) if n[-1] != '_'}
missing = [(f, n) for f, n in handled if n not in names]
say(len(handled) > 50 and not missing, f'the table has the {len(handled)} method names that code is generated for', str(missing))
# ---- every entry, with too few, with too many and with the right number of arguments
types = {'String': ['String'], 'Vec': ['Vec<String>', '[String; 1]'], 'Map': ['Map<String, String>'], 'Option': ['Option<i64>'], 'Result': ['Result<i64, String>'], 'Json': ['Json'], 'number': ['i64', 'u8'], 'float': ['f64', 'f32']}
assert set(types) == set(methods)
def counts(c): return [(k, k < c[0] or k > c[1]) for k in range(max(0, c[0] - 1), c[1] + 2)]
def args(k): return ', '.join(['1'] * k)
def errors(text):  # the lines where the number of arguments is wrong
    rc, out, err = run('check', f'e{abs(hash(text))}', text); return {int(n) for n in re.findall(r'error\[CL3006\][^\n]*\n --> [^\n]*?:(\d+):\d+', out + err)}
lines, expect = [], {}
for of, t in methods.items():
    for ty in types[of]:
        for amp in ('', '&mut '):
            for n, c in t.items():
                for k, off in counts(c): lines.append(f'fn f{len(lines)}(x: {amp}{ty}) {{ x.{n}({args(k)}); }}'); expect[len(lines)] = (off, f'{amp}{ty}.{n} with {k}')
for path, c in functions.items():
    for std in (('std::',) if path[0].islower() else ('',)):
        for k, off in counts(c):
            if (path, k) == ('thread::spawn', 1): continue  # with a closure
            kind = '::<i64>' if path.startswith('serde_json::from_') else ''
            lines.append(f'fn f{len(lines)}() {{ {std}{path}{kind}({args(k)}); }}'); expect[len(lines)] = (off, f'{path} with {k}')
wrong, size = [], 40
def chunk(i):
    got = errors('\n'.join(lines[i:i + size]) + '\nfn main() {}\n')
    return [expect[j + 1][1] + (': accepted' if expect[j + 1][0] else ': refused') for j in range(i, min(i + size, len(lines))) if (j - i + 1 in got) != expect[j + 1][0]]
with ThreadPoolExecutor(4) as pool: wrong = sum(pool.map(chunk, range(0, len(lines), size)), [])
say(not wrong, f'{len(lines)} calls of all {len(names)} methods and {len(functions)} functions: refused exactly where the number is wrong', '; '.join(wrong[:12]))
# The type checker does not know what a match binds.
programs = []
for of, t in methods.items():
    for n, c in t.items():
        for k, off in counts(c): programs.append((off, f'{of}.{n} with {k}', f'fn f(o: Option<{types[of][0]}>) {{ match o {{ Some(x) => {{ let mut y = x; y.{n}({args(k)}); }}, None => {{}} }} }}\nfn main() {{}}\n'))
with ThreadPoolExecutor(4) as pool: got = list(pool.map(lambda p: bool(errors(p[2])) == p[0], programs))
wrong = [p[1] for p, right in zip(programs, got) if not right]
say(not wrong, f'{len(programs)} calls on a receiver whose type is found later: the same', '; '.join(wrong[:12]))
# ---- a method of the program's own with a library name
setup = {'String': 'let mut x = String::from("Ab,1");', 'Vec': 'let mut x: Vec<String> = vec![String::from("a"), String::from("b")];', 'Map': 'let mut x: Map<String, i64> = Map::new(); x.insert("k", 4);',
         'Option': 'let x: Option<i64> = Some(3);', 'Result': 'let x: Result<i64, String> = Ok(3);', 'Json': 'let x = std::json::parse("{\\"a\\": [1, 2]}").unwrap();', 'number': 'let x: i64 = 9;', 'float': 'let x: f64 = 0.5;'}
given = {('String', 'push'): "'c'", ('String', 'replace'): '"b", "c"', ('String', 'slice'): '0, 2', ('Vec', 'get'): '1', ('Vec', 'slice'): '0, 1', ('Vec', 'insert'): '0, String::from("z")', ('Vec', 'set'): '0, String::from("z")', ('Vec', 'push'): 'String::from("z")', ('Vec', 'truncate'): '1', ('Vec', 'reserve'): '9', ('Vec', 'remove'): '0', ('Vec', 'swap_remove'): '0', ('Vec', 'swap'): '0, 1', ('Vec', 'resize'): '3, String::from("z")',
         ('Vec', 'extend'): 'vec![String::from("z")]', ('Vec', 'append'): '&mut vec![String::from("z")]', ('float', 'powi'): '2', ('Map', 'insert'): '"k", 9',
         ('Map', 'set'): '"k", 9', ('Json', 'at'): '0', ('Json', 'array_get'): '0', ('Json', 'set'): '"b", Json::int(5)', ('Json', 'push'): 'Json::int(5)', ('Json', 'eq'): 'Json::int(5)', ('Json', 'unwrap_or'): 'Json::int(5)', ('Option', 'unwrap_or'): '8', ('Result', 'unwrap_or'): '8'}
before = {('String', 'parse_i64'): 'let x = "41";', ('String', 'parse_f64'): 'let x = "4.5";', ('Json', 'at'): 'let x = std::json::parse("[1, 2]").unwrap();', ('Json', 'array_get'): 'let x = std::json::parse("[1, 2]").unwrap();', ('Json', 'push'): 'let x = std::json::parse("[1, 2]").unwrap();',
          ('Json', 'as_i64'): 'let x = Json::int(3);', ('Json', 'as_f64'): 'let x = Json::float(3.5);', ('Json', 'as_bool'): 'let x = Json::bool(true);', ('Json', 'as_str'): 'let x = Json::str("s");', ('Json', 'as_string'): 'let x = Json::str("s");',
          ('Result', 'unwrap_err'): 'let x: Result<i64, String> = Err(String::from("e"));', ('Option', 'unwrap_err'): '', ('Json', 'unwrap_err'): ''}
silent = {'push', 'push_str', 'clear', 'insert', 'set', 'sort', 'sort_unstable', 'reverse', 'truncate', 'reserve', 'extend', 'append', 'swap', 'resize', 'swap_remove', 'forget__'}
def use(of, n, late):
    k = takes[of][n][0]; a = given.get((of, n)) or ', '.join([{'number': '2', 'float': '1.5'}.get(of, '"b"')] * k); call = f'x.{n}({a})'; pre = before.get((of, n), setup[of])
    if not pre: return ''  # there is no error in one of these
    if n in ('alias__', 'shell__', 'last__'): return ''  # for the library itself: two names for one list, of which one is given up with forget__; shell__ and last__ count who holds it
    if late: pre += ' let o = Some(x); match o { Some(x) => {'
    end = '}, None => {} } }' if late else '}'
    show = {'String': 'println!("{}", x);', 'Vec': 'println!("{}", x.join("|"));', 'Map': 'println!("{}", x.get("k").unwrap());' if n not in ('clear', 'remove') else 'println!("{}", x.len());', 'Json': 'println!("{}", x);'}.get(of, '')
    if n in ('iter', 'iter_mut', 'into_iter'):
        do = f'for y in {call} {{ {"y.push_str(chr);" if n == "iter_mut" and of == "Vec" else ""} println!("{{}}", y); }}'
        if of == 'Map': do = f'let y = {call}; println!("{{}}", y.len());'
        return f'{{ let chr = "+"; {pre} {do} {"" if n == "into_iter" else show} {end}'
    if n in silent: return f'{{ {pre} {call}; {show} {end}'
    if n in ('get', 'pop', 'first', 'last') and of in ('Vec', 'Map'): return f'{{ {pre} let y = {call}.unwrap(); println!("{{}}", y); {end}' if not (of, n) == ('Map', 'get') else f'{{ {pre} let y = x.get("k").unwrap(); println!("{{}}", y); {end}'
    if n in ('as_bytes', 'bytes', 'lines', 'split', 'keys') or (n == 'clone' and of in ('Vec', 'Map')): return f'{{ {pre} let y = {call}; println!("{{}}", y.len()); {end}'
    if n == 'remove': return f'{{ {pre} {call}; {show} {end}'
    return f'{{ {pre} let y = {call}; println!("{{}}", y); {end}'
uses = [(of, n, use(of, n, late)) for late in (False, True) for of, t in methods.items() for n in t]; library = '\n'.join(f'fn u{i}() {u}' for i, (_, _, u) in enumerate(uses) if u)
calls = ' '.join(f'println!("{of}.{n}"); u{i}();' for i, (of, n, u) in enumerate(uses) if u)
rc, plain, err = run('run', 'plain', f'{library}\nfn main() {{ {calls} }}\n')
say(rc == 0 and plain.count('\n') > 400, f'each of the library\'s methods used on a type that is written and on one that is not ({sum(1 for u in uses if u[2])} in all)', (plain[-200:] + err)[:900])
for own in ('&self', '&mut self', 'self'):
    for two in (False, True):
        def impl(name, ret, value, more=''): return f'struct {name} {{ n: i64 }}\nimpl {name} {{ ' + ' '.join(f'fn {n}({own}{more}) -> {ret} {{ {value(i)} }}' for i, n in enumerate(names)) + ' }\n'
        decl = impl('Own', 'i64', lambda i: f'self.n + {i}') + (impl('Other', 'String', lambda i: f'format!("other {{}}", self.n + {i} + a * b - c)', ', a: i64, b: i64, c: i64') if two else '')
        mine, want = '', ''
        for i, n in enumerate(names):
            r = {'&self': '&', '&mut self': '&mut ', 'self': ''}[own]
            for t, ret, p in (('Own', '', ''), ('Other', 'other ', '2, 3, 6')) if two else (('Own', '', ''),):
                mine += f'{{ let mut a = {t} {{ n: 100 }}; println!("{{}}", a.{n}({p})); let mut b = {t} {{ n: 200 }}; let c = {r}b; println!("{{}}", c.{n}({p})); let mut o = Some({t} {{ n: 300 }}); match {r}o {{ Some(d) => println!("{{}}", d.{n}({p})), None => {{}} }} let l = vec![{t} {{ n: 400 }}]; for e in l {{ let mut f = e; println!("{{}}", f.{n}({p})); }} }}\n'
                want += ''.join(f'{ret}{h + i}\n' for h in (100, 200, 300, 400))
        rc, out, err = run('run', 'own' + own.replace(' ', '_').replace('&', 'r') + str(two), f'{decl}{library}\nfn main() {{ {mine} {calls} }}\n')
        at = next((i for i, (a, b) in enumerate(zip(out.split('\n'), (want + plain).split('\n'))) if a != b), None)
        say(rc == 0 and out == want + plain, f'{"two types" if two else "a type"} with all {len(names)} names as methods that take {own}: both are what they are', f'line {at}: {out.splitlines()[at - 1:at + 1] if at else ""} ' + (err or '')[:700])
sys.exit(bad)
PY
