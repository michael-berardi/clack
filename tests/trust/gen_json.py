#!/usr/bin/env python3
"""Programs that take Json values apart, change them and put them together again. Reading a part of one gives a copy of its own;
only what is changed through the value itself changes it. Worked out in Python at the same time: `gen_json.py CLACK [--programs N] [--seed S] [--asan CC]`."""
import argparse, concurrent.futures, copy, json, os, random, subprocess, sys, tempfile

PRELUDE = '''struct D { j: Json, n: i64 }
fn item(a: &Json, i: usize) -> Json { if !a.is_array() || i >= a.len() { return std::Json::array(); } a.at(i) }
fn field(a: &Json, k: &str) -> Json { if !a.is_object() || !a.has(k) { return std::Json::object(); } a.get(k) }
fn either(a: &Json) -> Json { if a.is_array() && a.len() > 1 { a.at(1) } else if a.is_object() && a.has("a") { a.get("a") } else { std::Json::null() } }
fn chosen(a: &Json, n: i64) -> Json { match n { 0 => item(a, 0), 1 => { let x = field(a, "b"); x } _ => a.clone() } }
fn maybe(a: &Json) -> Option<Json> { if a.is_array() && a.len() > 0 { Some(a.at(0)) } else { None } }
fn inner(d: &D) -> Json { either(&d.j) }
fn add(a: &Json, k: &str, v: Json) { if a.is_array() { a.push(v); } else if a.is_object() { a.set(k, v); } }
fn with(a: Json, n: i64) -> Json { add(&a, "w", std::Json::int(n)); a }
fn rebuilt(a: &Json) -> Json {
    let out = std::Json::array();
    let mut i: usize = 0;
    while a.is_array() && i < a.len() { let x = item(a, i); add(&x, "r", std::Json::int(1)); out.push(x); i += 1; }
    out
}
'''
def item(a, i): return a[i] if isinstance(a, list) and i < len(a) else []
def field(a, k): return a[k] if isinstance(a, dict) and k in a else {}
def either(a): return a[1] if isinstance(a, list) and len(a) > 1 else a['a'] if isinstance(a, dict) and 'a' in a else None
def chosen(a, n): return item(a, 0) if n == 0 else field(a, 'b') if n == 1 else a
def add(a, k, v):
    if isinstance(a, list): a.append(copy.deepcopy(v))
    elif isinstance(a, dict): a[k] = copy.deepcopy(v)
def with_(a, n): a = copy.deepcopy(a); add(a, 'w', n); return a
def rebuilt(a):
    out = copy.deepcopy(a) if isinstance(a, list) else []
    for x in out: add(x, 'r', 1)
    return out

class Gen:
    def __init__(g, seed): g.r = random.Random(seed); g.k = 0; g.vars = []
    def value(g, depth=0):
        pick = g.r.random()
        if depth > 2 or pick < .2: return g.r.choice([1, 'text', True, None, g.r.randint(0, 99)])
        if pick < .6: return [g.value(depth + 1) for _ in range(g.r.randint(0, 3))]
        return {k: g.value(depth + 1) for k in 'abc'[:g.r.randint(0, 3)]}
    def expr(g, depth=0):
        r = g.r; pick = r.randint(0, 13)
        if not g.vars or pick == 0 or depth > 2:
            v = g.value(); text = json.dumps(json.dumps(v))
            return f'std::json::parse({text}).unwrap()', lambda e: copy.deepcopy(v)
        x = r.choice(g.vars); i = r.randint(0, 2); k = r.choice('abw')
        if pick == 1: return f'item(&{x}, {i})', lambda e: item(e[x], i)
        if pick == 2: return f'field(&{x}, "{k}")', lambda e: field(e[x], k)
        if pick == 3: return f'either(&{x})', lambda e: either(e[x])
        if pick == 4: return f'chosen(&{x}, {i})', lambda e: chosen(e[x], i)
        if pick == 5: return f'{x}.clone()', lambda e: e[x]
        if pick == 6: return f'(if {x}.is_array() && {x}.len() > {i} {{ {x}.at({i}) }} else {{ {x}.clone() }})', lambda e: e[x][i] if isinstance(e[x], list) and len(e[x]) > i else e[x]
        if pick == 7: return f'(if {x}.is_object() && {x}.has("{k}") {{ let q = {x}.get("{k}"); q }} else {{ std::Json::null() }})', lambda e: e[x][k] if isinstance(e[x], dict) and k in e[x] else None
        if pick == 8: return f'rebuilt(&{x})', lambda e: rebuilt(e[x])
        if pick == 9: return f'maybe(&{x}).unwrap_or(std::Json::null())', lambda e: e[x][0] if isinstance(e[x], list) and e[x] else None
        if pick == 10: return f'match maybe(&{x}) {{ Some(m) => m, None => {x}.clone() }}', lambda e: e[x][0] if isinstance(e[x], list) and e[x] else e[x]
        if pick == 11: return f'inner(&D {{ j: {x}.clone(), n: {i} }})', lambda e: either(e[x])
        text, get = g.expr(depth + 1)
        if pick == 12: return f'with({text}, {i})', lambda e: with_(get(e), i)
        return f'{{ let part = {text}; part }}', get
    def step(g, pad, depth):
        """One statement: its lines, and what it does to (names, output)."""
        r = g.r; pick = r.randint(0, 9)
        if pick < 4 or not g.vars:
            g.k += 1; n = f'v{g.k}'; text, get = g.expr(); g.vars.append(n)
            def let(e, out): e[n] = copy.deepcopy(get(e))
            return [f'{pad}let mut {n} = {text};'], let
        x = r.choice(g.vars)
        if pick < 6:
            text, get = g.expr(); k = r.choice('abz')
            def put(e, out): v = copy.deepcopy(get(e)); add(e[x], k, v)
            return [f'{pad}add(&{x}, "{k}", {text});'], put
        if pick == 6:
            text, get = g.expr()
            def assign(e, out): e[x] = copy.deepcopy(get(e))
            return [f'{pad}{x} = {text};'], assign
        if pick == 7 and depth < 2:
            times = r.randint(0, 3); known = len(g.vars); body = [g.step(pad + '    ', depth + 1) for _ in range(r.randint(1, 4))]; del g.vars[known:]
            def loop(e, out):
                for _ in range(times):
                    for _, do in body: do(e, out)
            return [f'{pad}for _ in 0..{times} {{', *(l for ls, _ in body for l in ls), f'{pad}}}'], loop
        def show(e, out): out.append(json.dumps(e[x], separators=(',', ':')))
        return [f'{pad}println!("{{}}", {x}.stringify());'], show
    def program(g):
        steps = [g.step('    ', 0) for _ in range(g.r.randint(6, 22))]
        for x in list(g.vars):
            steps.append(([f'    println!("{{}}", {x}.stringify());'], lambda e, out, x=x: out.append(json.dumps(e[x], separators=(',', ':')))))
        env, out = {}, []
        for _, do in steps: do(env, out)
        return PRELUDE + 'fn run() {\n' + '\n'.join(l for ls, _ in steps for l in ls) + '\n}\nfn main() { run(); run(); }\n', out + out  # main itself releases nothing when it ends

def one(a, seed, tmp):
    text, want = Gen(seed).program()
    if sum(map(len, want)) > 200000: return 'big', ''
    src = os.path.join(tmp, f'{seed}.cl'); exe = src[:-3]
    open(src, 'w').write(text)
    env = dict(os.environ, **({'CC': a.asan} if a.asan else {}))
    b = subprocess.run([a.clack, 'build', '--no-cache', *(['--release'] if seed % 2 else []), '-o', exe, src], capture_output=True, text=True, env=env)
    if b.returncode: return 'refused', b.stderr[:600]
    try: p = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired: return 'BAD', 'does not end'
    got = p.stdout.splitlines()
    if p.returncode or got != want:
        at = next((i for i, (x, y) in enumerate(zip(got, want)) if x != y), min(len(got), len(want)))
        return 'BAD', f'exit {p.returncode}, line {at + 1}: expected {want[at:at + 1]}, printed {got[at:at + 1]} {p.stderr[:400]}'
    os.remove(exe); return 'ok', ''

if __name__ == '__main__':
    p = argparse.ArgumentParser(); p.add_argument('clack'); p.add_argument('--programs', type=int, default=60); p.add_argument('--seed', type=int, default=0)
    p.add_argument('--asan', default=''); p.add_argument('--keep', default=''); a = p.parse_args(); a.clack = os.path.abspath(a.clack)
    bad = 0; count = {}
    with tempfile.TemporaryDirectory(prefix='clack-json.') as tmp, concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        tmp = a.keep or tmp; os.makedirs(tmp, exist_ok=True)
        for seed, (how, why) in zip(range(a.seed, a.seed + a.programs), pool.map(lambda s: one(a, s, tmp), range(a.seed, a.seed + a.programs))):
            count[how] = count.get(how, 0) + 1
            if how in ('BAD', 'refused'): bad += 1; print(seed, how, why) if bad < 12 else None
    print(', '.join(f'{n} {k}' for k, n in sorted(count.items()))); sys.exit(1 if bad else 0)
