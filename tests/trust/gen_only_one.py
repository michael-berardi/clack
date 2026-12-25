#!/usr/bin/env python3
"""There is only one of what holds a `&mut`: every way to read it out of every place, compared with rustc.

Enumerates  what holds it (Option, Result, Vec, Map, array, tuple, struct, enum, and each of them in each other)
          x where that lives (variable, parameter, behind & and &mut, field, element, loop variable, match binding)
          x how it is read (as it is, *, field, index, every accessor, clone, into_iter, iter, iter_mut, match, ?, & and &mut)
          x where the value goes (let, block, if, match arm, assignment, literals, argument, receiver, return, cast, statement)
          x how often and what happens then (once, twice in turn, twice at once, the place used again, the place changed meanwhile, all of
            the Vec replaced through it: `*x = ..`).
Each program is written once and is valid syntax for both compilers. Where Clack lends on purpose what rustc would move (a loop over a
`&mut` variable, a match on what is behind a `&mut` or in an element), rustc gets the lending spelled out: «Clack‖Rust».

What must hold: rustc refuses it for ownership -> Clack refuses it. Clack accepts it -> it runs clean under AddressSanitizer, and prints
what rustc's program prints. What Clack refuses and rustc accepts is counted by class, with what an older compiler says of it.

usage: gen_only_one.py CLACK [--full | --more N] [--old CLACK051] [--keep DIR] [--jobs N] [--only SUBSTRING] [--types REGEX]"""
import argparse, collections, hashlib, json, os, re, shutil, signal, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

V = 'Vec<i64>'
LOOK = 'println!("{}", $.len());'
HOLDERS = 'ORLMATSE'
# ---- types: 'OTD' is Option<(&mut Vec<i64>, i64)>
def ty(c, life=''):
    """The type of c; `life` is only for Rust."""
    h, x = c[0], c[1:]
    if h == 'D': return f'&«‖{life}»mut {V}' if life else f'&mut {V}'
    i = ty(x, life)
    if h in 'SE': return f'{h}_{x}' + (f'«‖<{life.strip()}>»' if life else '')
    return {'O': f'Option<{i}>', 'R': f'Result<{i}, i64>', 'L': f'Vec<{i}>', 'M': f'Map<String, {i}>', 'A': f'[{i}; 1]', 'T': f'({i}, i64)'}[h]
def zty(z, life='', out=''):
    mode, c = z
    if mode == 'own': return ty(c, life)
    if mode == 'ref' and c == 'D': return f'&«‖{out}»{V}' if out else f'&{V}'
    return '&' + (f'«‖{out}»' if out else '') + ('mut ' if mode == 'mut' else '') + ty(c, life)
class Prog:
    """One program: its variables, and the declarations it needs."""
    def __init__(self): self.vars, self.need, self.fns, self.z = 0, set(), [], 0
    def var(self): self.vars += 1; return f'v{self.vars}'
    def name(self): self.z += 1; return f'z{self.z}'
    def make(self, c):
        h, x = c[0], c[1:]
        if h == 'D': return f'&mut {self.var()}'
        self.need.add(c)
        if h == 'L': return f'vec![{self.make(x)}, {self.make(x)}]'
        i = self.make(x)
        if h == 'M': return f'{{ let mut m: {ty(c)} = Map::new(); m.insert("k", {i}); m }}'
        return {'O': f'Some({i})', 'R': f'Ok({i})', 'A': f'[{i}]', 'T': f'({i}, 1)', 'S': f'S_{x} {{ r: {i}, n: 1 }}', 'E': f'E_{x}::One({i})'}[h]
    def walk(self, c, n, isref, amp, leaf):
        """Goes into n, a name or a place of type c, and does `leaf` with the Vec."""
        h, x = c[0], c[1:]
        if h == 'D': return leaf.replace('$', n)
        self.need.add(c)
        if h == 'M':  # nothing in a Map can be changed in place
            z = self.name(); return f'match {n}.get("k") {{ Some({z}) => {{ {self.walk(x, z, True, "&", LOOK)} }}, None => {{}} }}'
        if h in 'ORE':
            z = self.name(); some, none = {'O': ('Some', 'None'), 'R': ('Ok', 'Err(_e)'), 'E': (f'E_{x}::One', f'E_{x}::Nil')}[h]
            return f'match {"" if isref else amp}{n} {{ {some}({z}) => {{ {self.walk(x, z, True, amp, leaf)} }}, {none} => {{}} }}'
        return self.walk(x, n + {'L': '[0]', 'A': '[0]', 'T': '.0', 'S': '.r'}[h], False, amp, leaf)
    def touch(self, z, n): return self.walk(z[1], n, z[0] != 'own' and n.isidentifier(), '&mut ', '$.push(7);')
    def look(self, z, n): return self.walk(z[1], n, z[0] != 'own' and n.isidentifier(), '&', LOOK)
def declared(c):
    p, x = Prog(), c[1:]
    if c[0] == 'S':
        return [f"struct S_{x}«‖<'a>» {{ r: {ty(x, chr(39)+'a ')}, n: i64 }}",
                f"impl«‖<'a>» S_{x}«‖<'a>» {{ fn eat(«‖mut »self) {{ {p.walk(x, 'self.r', False, '&mut ', '$.push(7);')} }} fn peek(&self) {{ {p.walk(x, 'self.r', False, '&', 'println!(\"{}\", $.len());')} }} fn poke(&mut self) {{ {p.walk(x, 'self.r', False, '&mut ', '$.push(7);')} }} }}"]
    if c[0] == 'E':
        m = lambda amp, leaf: p.walk(c, 'self', True, amp, leaf)
        return [f"enum E_{x}«‖<'a>» {{ One({ty(x, chr(39)+'a ')}), Nil }}",
                f"impl«‖<'a>» E_{x}«‖<'a>» {{ fn eat(self) {{ match self {{ E_{x}::One(«‖mut »y) => {{ {p.walk(x, 'y', False, '&mut ', '$.push(7);')} }}, E_{x}::Nil => {{}} }} }} fn peek(&self) {{ {m('&', 'println!(\"{}\", $.len());')} }} fn poke(&mut self) {{ {m('&mut ', '$.push(7);')} }} }}"]
    return []
def inner(c):
    while c: yield c; c = c[1:]
# ---- where it lives
class Place:
    """P is a place of type c. Q is a reference to it that has a name. `held`: behind a `&mut` or in an element, so that nothing leaves it."""
    def __init__(s, pre, P, Q=None, mode='own', post='', held=False, param=None, arg=None, rest=None):
        s.pre, s.P, s.Q, s.mode, s.post, s.held, s.param, s.arg, s.rest = pre, P, Q, mode, post, held, param, arg, rest
def places(p, c):
    t = ty(c); ref = {'ref': '&', 'mut': '&mut '}
    def base(k):  # a variable, with what is needed for it
        if k == 'p': return f'let mut p: {t} = {p.make(c)};'
        if k == 's': p.need.add('S' + c); return f'let mut s: S_{c} = S_{c} {{ r: {p.make(c)}, n: 5 }};'
        if k == 't': return f'let mut s: ({t}, i64) = ({p.make(c)}, 5);'
        if k == 'l': return f'let mut l: Vec<{t}> = vec![{p.make(c)}];'
        if k == 'a': return f'let mut l: [{t}; 1] = [{p.make(c)}];'
        if k == 'o': return f'let mut o: Option<{t}> = Some({p.make(c)});'
    yield 'local', lambda: Place(base('p'), 'p')
    yield 'param', lambda: Place(base('p'), 'p', param=f'«‖mut »p: {t}', arg='p')
    for m, r in ref.items():
        yield 'local' + m, lambda m=m, r=r: Place(base('p') + f' let «‖mut »q = {r}p;', '(*q)', 'q', m, held=m == 'mut')
        yield 'param' + m, lambda m=m, r=r: Place(base('p'), '(*q)', 'q', m, held=m == 'mut', param=(m, 'q'), arg=f'{r}p')
        yield 'field' + m, lambda m=m, r=r: Place(base('s') + f' let q = {r}s;', 'q.r', None, m, held=m == 'mut')
        yield 'loop' + m, lambda m=m, r=r: Place(base('l') + f' for «‖mut »q in {r}l {{', '(*q)', 'q', m, ' }', held=m == 'mut')
        yield 'bind' + m, lambda m=m, r=r: Place(base('o') + f' match {r}o {{ Some(q) => {{', '(*q)', 'q', m, ' }, None => {} }', held=m == 'mut')
    yield 'field', lambda: Place(base('s'), 's.r', rest='s.n')
    yield 'tuple', lambda: Place(base('t'), 's.0', rest='s.1')
    yield 'elem', lambda: Place(base('l'), 'l[0]', held=True)
    yield 'aelem', lambda: Place(base('a'), 'l[0]', held=True)
    yield 'loop', lambda: Place(base('l') + ' for «‖mut »p in l {', 'p', post=' }')
    yield 'bind', lambda: Place(base('o') + ' match o { Some(«‖mut »p) => {', 'p', post=' }, None => {} }')
# ---- how it is read: a value, or something that opens a block with the name in it
def reads(p, c, w):
    h, x = c[0], c[1:]
    val = lambda y, z, **k: ('val', y, z, k)
    yield 'plain', lambda: val(w.P, ('own', c))
    if w.Q: yield 'name', lambda: val(w.Q, (w.mode, c))
    yield 'amp', lambda: val('&' + w.P, ('ref', c))
    yield 'ampmut', lambda: val('&mut ' + w.P, ('mut', c))
    if h == 'D':
        yield 'reborrow', lambda: val(f'&mut *{w.P}', ('own', c))
        yield 'reshare', lambda: val(f'&*{w.P}', ('ref', c))
        yield 'cast', lambda: val(f'(«{w.P}‖&mut *{w.P}» as &mut {V})', ('own', c))
        return
    for via, b, m in [('', w.P, 'own')] + ([('q', w.Q, w.mode)] if w.Q else []):
        own = lambda y, **k: val(y, ('own', x), **k)
        if h in 'TSLA': yield via + 'part', lambda b=b, own=own: own(b + {'L': '[0]', 'A': '[0]', 'T': '.0', 'S': '.r'}[h])
        if h in 'OR':
            yield via + 'unwrap', lambda b=b: own(f'{b}.unwrap()')
            yield via + 'expect', lambda b=b: own(f'{b}.expect("some")')
            yield via + 'unwrap_or', lambda b=b: own(f'{b}.unwrap_or({p.make(x)})')
            yield via + 'try', lambda b=b: own(f'{b}?', tried=h)
        if h in 'LA':
            for n in ('get(0)', 'first()', 'last()'): yield via + n[:3], lambda b=b, n=n: val(f'{b}.{n}.unwrap()', ('ref', x))
        if h == 'L': yield via + 'pop', lambda b=b: own(f'{b}.pop().unwrap()')
        if h == 'M': yield via + 'get', lambda b=b: val(f'{b}.get("k").unwrap()', ('ref', x))
        yield via + 'clone', lambda b=b: val(f'{b}.clone()', ('own', c))
        if h in 'LA':
            over = {'own': ('own', x), 'ref': ('ref', x), 'mut': ('mut', x)}[m]
            loops = [('for', b if m != 'mut' else f'«{b}‖&mut *{b}»', over), ('into', f'{b}.into_iter()', over), ('iter', f'{b}.iter()', ('ref', x)), ('iter_mut', f'{b}.iter_mut()', ('mut', x))]
            if not via: loops += [('foramp', f'&{b}', ('ref', x)), ('foramut', f'&mut {b}', ('mut', x))]
            for n, it, z in loops:
                yield via + n, lambda it=it, z=z: ('open', lambda a: f'for «‖mut »{a} in {it} {{', z, ' }')
                yield via + n + '_kept', lambda it=side(it, False), z=z: ('open', lambda a: f'let «‖mut »i{a} = {it}; for «‖mut »{a} in i{a} {{', z, ' }')
        if h in 'ORE':
            some, none = {'O': ('Some', 'None'), 'R': ('Ok', 'Err(_e)'), 'E': (f'E_{x}::One', f'E_{x}::Nil')}[h]
            ms = [('match', b if m != 'own' or not w.held else f'«{b}‖&mut {b}»', m)] + ([] if via else [('matchamp', f'&{b}', 'ref'), ('matchamut', f'&mut {b}', 'mut')])
            for n, s, mm in ms:
                yield via + n, lambda s=s, mm=mm: ('open', lambda a: f'match {s} {{ {some}({"«‖mut »" if mm == "own" and not s.startswith("«") else ""}{a}) => {{', (mm, x), f' }}, {none} => {{}} }}')
# ---- where the value goes: (statement that names it, the place it is then in)
def goes(p, y, z, w):
    t = zty(z)
    yield 'let', lambda a: (f'let mut {a} = {y};', a)
    yield 'typed', lambda a: (f'let mut {a}: {t} = {y};', a)
    yield 'block', lambda a: (f'let mut {a} = {{ {y} }};', a)
    yield 'typedblock', lambda a: (f'let mut {a}: {t} = {{ {y} }};', a)
    yield 'if', lambda a: (f'let mut {a} = if yes {{ {y} }} else {{ panic!("no") }};', a)
    yield 'arm', lambda a: (f'let mut {a} = match 1 {{ 1 => {y}, _ => panic!("no") }};', a)
    yield 'unsafe', lambda a: (f'let mut {a} = unsafe {{ {y} }};', a)
    if z[0] == 'own': yield 'assign', lambda a: (f'let mut {a}: {t} = {p.make(z[1])}; {a} = {y};', a)
    yield 'intuple', lambda a: (f'let mut {a} = ({y}, 1);', f'{a}.0')
    yield 'inarray', lambda a: (f'let mut {a} = [{y}];', f'{a}[0]')
    yield 'invec', lambda a: (f'let mut {a} = vec![{y}];', f'{a}[0]')
    if z[0] == 'own':
        yield 'instruct', lambda a: (p.need.add('S' + z[1]) or f'let mut {a} = S_{z[1]} {{ r: {y}, n: 1 }};', f'{a}.r')
        yield 'inenum', lambda a: (p.need.add('E' + z[1]) or f'let mut {a} = E_{z[1]}::One({y});', ('own', 'E' + z[1]))
        yield 'insome', lambda a: (f'let mut {a} = Some({y});', ('own', 'O' + z[1]))
        yield 'pushed', lambda a: (f'let mut {a}: Vec<{t}> = vec![]; {a}.push({y});', f'{a}[0]')
def eater(z, kind):
    p = Prog(); n = f'{kind}_{z[0]}_{z[1]}'
    if kind == 'both': return n, f'fn {n}(«‖mut »a: {zty(z)}, «‖mut »b: {zty(z)}) {{ {p.touch(z, "b") if z[0] != "ref" else p.look(z, "b")} {p.look(z, "a")} }}'
    return n, f'fn {n}(«‖mut »a: {zty(z)}) {{ {p.touch(z, "a") if z[0] != "ref" else p.look(z, "a")} }}'
USES = ('once', 'turn', 'atonce', 'again', 'changed', 'rest', 'replaced')
def replaced(s): return re.sub(r'([\w.()*\[\]]+)\.push\(7\);', r'*\1 = vec![7, 8, 9];', s)
def then(p, use, w, c, one, z):
    """one(k) -> (open, do, look, close) for the k-th read."""
    o1, d1, l1, c1 = one(1); src = ('own', c)
    if use == 'once': return f'{o1} {d1} {l1}{c1}'
    if use == 'write': return f'{o1} {one.write(1)}{c1}'
    if use == 'replaced': return f'{o1} {replaced(one.write(1))}{c1} {p.look(src, w.P)}' if one.write(1) else None
    if use == 'again': return f'{o1} {d1}{c1} {p.look(src, w.P)}'
    if use == 'changed': return f'{o1} {p.touch(src, w.P)} {l1}{c1}'
    if use == 'rest': return f'{o1} {d1} println!("{{}}", {w.rest}); {l1}{c1}' if w.rest else None
    o2, d2, l2, c2 = one(2)
    if use == 'turn': return f'{o1} {d1}{c1} {o2} {d2}{c2}'
    return f'{o1} {o2} {d2} {l1} {d1}{c2}{c1}'
def programs(codes, want=None):
    """(key, text of the functions, declarations needed). `want(key)` picks."""
    for c in codes:
        for where, _ in places(Prog(), c):
            w0 = dict(places(Prog(), c))[where](); w0names = [n for n, _ in reads(Prog(), c, w0)]
            for how in w0names:
                q = Prog(); r = dict(reads(q, c, dict(places(q, c))[where]()))[how]()
                z = r[2]
                if r[0] == 'open': gos = ['bound']
                else:
                    gos = [n for n, _ in goes(q, r[1], z, w0)] + ['argument', 'both', 'statement']
                    if z[1] == 'D' or z[1][0] in 'SE': gos.append('receiver')
                    if w0.param: gos += ['returned', 'tail']
                for go in gos:
                    uses = USES if go not in ('argument', 'statement', 'receiver', 'both') else ('once', 'turn', 'again', 'rest') if go != 'both' else ('once',)
                    if z[0] == 'ref' and go not in ('argument', 'statement', 'receiver', 'both'): uses += ('write',)
                    if z[0] == 'ref' and go == 'receiver': uses += ('write',)
                    for use in uses:
                        key = '/'.join((c, where, how, go, use))
                        if want and not want(key): continue
                        s = build(c, where, how, go, use)
                        if s: yield (key,) + s
def build(c, where, how, go, use):
    p = Prog(); w = dict(places(p, c))[where]()
    if use == 'rest' and not w.rest: return None
    def fresh(): return dict(reads(p, c, w))[how]()
    r = fresh(); z = r[2]; tried = r[0] == 'val' and r[3].get('tried'); fns = []; main_extra = ''
    inner_fn = bool(w.param) and go not in ('returned', 'tail')
    def one(k):
        a = 'ab'[k - 1]; r = fresh() if k > 1 else one.first
        if r[0] == 'open': o, at, close = r[1](a), a, r[3]
        elif go in ('argument', 'statement', 'receiver', 'both'):
            y = r[1]
            if go == 'statement': return f'{y};', '', '', ''
            if go == 'receiver':
                do = ('.push(7)', '.len()') if z[1] == 'D' else ('.eat()', '.peek()')
                if use == 'write': return f'{y}{".poke()" if z[1] != "D" else ".push(7)"};', '', '', ''
                return (f'{y}{do[0]};' if z[0] == 'own' else f'{y}{do[0] if z[1] == "D" else ".poke()"};' if z[0] == 'mut' else f'println!("{{}}", {y}.len());' if z[1] == 'D' else f'{y}.peek();'), '', '', ''
            n, text = eater(z, go); p.need.add(('fn', n, text)); p.need.add(z[1])
            return f'{n}({y}{", " + fresh()[1] if go == "both" else ""});', '', '', ''
        elif go in ('returned', 'tail'):
            o, at, close = f'let mut {a} = get@({w.arg});', a, ''
        else:
            o, at = dict(goes(p, r[1], z, w))[go](a); close = ''
        zz, n = (at, a) if isinstance(at, tuple) else (z, at)
        one.write = lambda k: p.touch(zz, n)
        return o, (p.look if z[0] == 'ref' else p.touch)(zz, n), p.look(zz, n), close
    one.first = r; one.write = lambda k: ''
    body = then(p, use, w, c, one, z)
    if body is None: return None
    ret = {'O': ('Option<i64>', 'Some(0)'), 'R': ('Result<i64, i64>', 'Ok(0)'), None: ('', '')}[tried or None]
    arrow = f' -> {ret[0]}' if tried else ''
    # What is behind the `&` holds the `&mut`: `*q` of a `&Vec<i64>` is a Vec, which Clack copies.
    par = w.param if not isinstance(w.param, tuple) else f'{w.param[1]}: {"&" + ty(c) if w.param[0] == "ref" else zty((w.param[0], c))}'
    if inner_fn:
        fns.append(f'fn go@({par}){arrow} {{ let yes = true; {body} {ret[1]} }}'); body = f'{"let _r = " if tried else ""}go@({w.arg});'
    elif go in ('returned', 'tail'):
        if tried: return None
        byref = isinstance(w.param, tuple); A, B = "'a ", "'b "
        par = f'«‖mut »p: {ty(c, A)}' if not byref else f'q: {zty((w.param[0], c), A, B)}'
        lent = byref and (z[0] != 'own' or z[1] == 'D')
        out = zty(z, A, B if byref else A) if z[0] != 'own' else ty(z[1], B if lent else A)
        y = r[1]; fns.append(f"fn get@«‖<'b, 'a>»({par}) -> {out} {{ {'return ' + y + ';' if go == 'returned' else y} }}")
    elif tried:
        pass
    pre = w.pre
    if tried and not inner_fn:
        fns.append(f'fn main@() {{ let _r = run@(); }}'); head = f'fn run@(){arrow}'
    else: head, ret = 'fn main@()', ('', '')
    text = f'{pre} {body}{w.post}'
    decl = ' '.join(f'let mut v{i}: {V} = vec![{i}];' for i in range(1, p.vars + 1)); shown = ' '.join(f'println!("v{i} {{}} {{}}", v{i}.len(), v{i}[0]);' for i in range(1, p.vars + 1))
    fns.append(f'{head} {{ let yes = true; {decl} {{ {text} }} {shown} {ret[1]} }}')
    need = set()
    for n in p.need: need.update([n] if isinstance(n, tuple) else [i for i in inner(n) if i[0] in 'SE'])
    return fns, need
def side(s, rust): return re.sub(r'«([^‖«»]*)‖([^«»]*)»', lambda m: m.group(2 if rust else 1), re.sub(r'«([^‖«»]*)‖([^«»]*)»', lambda m: m.group(2 if rust else 1), s))
def headers(needs):
    types = sorted({n for n in needs if isinstance(n, str)}, key=lambda n: (len(n), n)); out = []
    fns = sorted({n for n in needs if isinstance(n, tuple)})
    more = {i for _, n, _ in fns for i in inner(n.split('_')[-1]) if i[0] in 'SE'}
    for c in sorted(set(types) | more, key=lambda n: (len(n), n)): out += declared(c)
    return out + [t for _, _, t in fns]
RUST = '''#![allow(warnings)]
struct Map<K, V> { v: Vec<(K, V)> }
impl<V> Map<String, V> { fn new() -> Self { Map { v: Vec::new() } } fn insert(&mut self, k: &str, x: V) { self.v.push((k.to_string(), x)); } fn get(&self, k: &str) -> Option<&V> { self.v.iter().find(|e| e.0 == k).map(|e| &e.1) } }
impl<V> std::ops::Index<&str> for Map<String, V> { type Output = V; fn index(&self, k: &str) -> &V { self.get(k).unwrap() } }
impl<V> std::ops::IndexMut<&str> for Map<String, V> { fn index_mut(&mut self, k: &str) -> &mut V { &mut self.v.iter_mut().find(|e| e.0 == k).unwrap().1 } }'''.split('\n')
OWNERSHIP = set('E0381 E0382 E0384 E0499 E0502 E0503 E0505 E0506 E0507 E0508 E0509 E0510 E0515 E0521 E0594 E0596 E0597 E0713 E0716'.split())
def whole(batch, rust, main):
    lines = list(RUST) if rust else []; owner = {}
    lines += [side(t, rust) for t in headers(set().union(*(b[2] for b in batch)) if batch else [])]
    for i, (key, fns, _) in enumerate(batch):
        for f in fns: lines.append(side(f, rust).replace('@', str(i))); owner[len(lines)] = i
    lines.append('fn main() { ' + (' '.join(f'println!("#{i}"); main{i}();' for i in range(len(batch))) if main else '') + ' }')
    return '\n'.join(lines) + '\n', owner
def run(cmd, env=None, limit=120):
    """Runs cmd in a process group of its own, which ends with it or after `limit` seconds."""
    with subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors='replace', env=env, start_new_session=True) as p:
        def end():
            try: os.killpg(p.pid, signal.SIGKILL)
            except (ProcessLookupError, PermissionError): pass
        try: out, err = p.communicate(timeout=limit); rc = p.returncode
        except subprocess.TimeoutExpired: end(); out, err = p.communicate(); rc = -signal.SIGKILL; err += f'ERROR: timeout after {limit}s'
        finally: end()
    return subprocess.CompletedProcess(cmd, rc, out, err)
def rust_says(tmp, n, batch):
    """For each program: 'ok', or the first error's code."""
    left, said, out = list(batch), {}, {}
    for turn in range(9):
        text, owner = whole(left, True, turn > 0 or True); path = f'{tmp}/r{n}.rs'; open(path, 'w').write(text)
        r = run(['rustc', '--edition', '2021', '--error-format=json', '--emit=metadata', '-o', f'{tmp}/r{n}.rmeta', path])
        bad = {}
        for l in r.stderr.split('\n'):
            if not l.startswith('{'): continue
            d = json.loads(l)
            if d.get('level') != 'error' or not d['spans']: continue
            at = next((s for s in d['spans'] if s['is_primary']), d['spans'][0])
            while at['file_name'] != path and at.get('expansion'): at = at['expansion']['span']  # inside a macro of the library
            at = at['line_start'] if at['file_name'] == path else 0
            if at not in owner: sys.exit(f'the declarations are not valid Rust: {d["rendered"]}')
            code = (d['code'] or {}).get('code') or 'lifetime'
            if code == 'E0599' and 'clone' in d['message']: code = 'clone'
            bad.setdefault(owner[at], []).append((code, d['message']))
        if not bad: break
        for i, e in bad.items(): said[left[i][0]] = e[0]
        left = [b for i, b in enumerate(left) if i not in bad]
    else: sys.exit('rustc does not settle')
    if r.returncode: sys.exit(r.stderr[:2000])
    if left:
        exe = f'{tmp}/r{n}'; r = run(['rustc', '--edition', '2021', '-C', 'opt-level=0', '-C', 'debuginfo=0', '-o', exe, path])
        out = run_all(exe, left)
        os.remove(exe)
    for b in batch: said.setdefault(b[0], ('ok', ''))
    return said, out
def run_all(exe, batch, env=None):
    r = run([exe], env=env); parts = re.split(r'^#(\d+)\n', r.stdout, flags=re.M)
    got = {batch[int(parts[i])][0]: parts[i + 1] for i in range(1, len(parts) - 1, 2)}
    if r.returncode: got[batch[int(parts[-2])][0] if len(parts) > 2 else batch[0][0]] = f'exit {r.returncode}: ' + (re.search(r'(ERROR: \S+ \S+|panic[^\n]*)', r.stderr) or [r.stderr[:200]])[0]
    return got
def clack_says(clack, path, env):
    r = run([clack, 'check', path], env=env)
    if not r.returncode: return 'ok'
    if r.returncode < 0: return f'crash {r.returncode}'
    m = re.search(r'error\[(\w+)\]: (.*)', r.stdout + r.stderr); return f'{m.group(1)} {m.group(2)}' if m else 'error'
def clack_runs(clack, tmp, n, batch, env):
    """What each accepted program prints under AddressSanitizer."""
    path = f'{tmp}/c{n}.cl'; open(path, 'w').write(whole(batch, False, True)[0]); exe = f'{tmp}/c{n}'
    r = run([clack, 'build', '-o', exe, path], env=env)
    if r.returncode:
        if len(batch) == 1: return {batch[0][0]: 'build: ' + (re.search(r'error[^\n]*', r.stdout + r.stderr) or ['?'])[0]}
        h = len(batch) // 2; return {**clack_runs(clack, tmp, n + 'a', batch[:h], env), **clack_runs(clack, tmp, n + 'b', batch[h:], env)}
    got = run_all(exe, batch, env); os.remove(exe)
    missing = [b for b in batch if b[0] not in got]
    if missing: got.update(clack_runs(clack, tmp, n + 'm', missing, env))
    return got
def main():
    a = argparse.ArgumentParser(); a.add_argument('clack'); a.add_argument('--full', action='store_true'); a.add_argument('--more', type=int, default=1); a.add_argument('--old'); a.add_argument('--keep'); a.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 4)); a.add_argument('--only'); a.add_argument('--types', default='.'); a.add_argument('--show', type=int, default=12)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))  # so that what it started ends too
    o = a.parse_args(); tmp = tempfile.mkdtemp(prefix='clack-only-one.'); env = dict(os.environ, CLACK_CACHE_DIR=f'{tmp}/cache', ASAN_OPTIONS='detect_stack_use_after_return=1' + ('' if sys.platform == 'darwin' else ':detect_leaks=0'))
    asan = f'{tmp}/cc'; open(asan, 'w').write('#!/bin/sh\nexec %s -fsanitize=address -fno-omit-frame-pointer "$@"\n' % os.environ.get('CC', 'cc')); os.chmod(asan, 0o755); env['CC'] = asan
    singles = ['D'] + [h + 'D' for h in HOLDERS]; pairs = [g + h + 'D' for g in HOLDERS for h in HOLDERS]
    singles, pairs = ([c for c in cs if re.search(o.types, c)] for cs in (singles, pairs))
    # Quick: every holder alone, some in each other, and of all combinations one in so many, always the same; --more N takes N times as many.
    def quick(key): return int(hashlib.sha256(key.encode()).hexdigest(), 16) % (36 if len(key.split('/')[0]) < 3 else 540) < o.more
    want = (lambda k: o.only in k) if o.only else None if o.full else quick
    jobs = o.jobs; size = 400; pool = ThreadPoolExecutor(jobs); bad = 0; count = collections.Counter(); wrong, classes, notes = [], collections.defaultdict(list), collections.defaultdict(list)
    def batches():
        b = []
        for x in programs(singles + pairs, want):
            b.append(x)
            if len(b) == size: yield b; b = []
        if b: yield b
    def job(n, batch):
        said, out = rust_says(tmp, n, batch); rows = []; passed = []
        for i, b in enumerate(batch):
            path = f'{tmp}/p{n}_{i}.cl'; open(path, 'w').write(whole([b], False, True)[0])
            c = clack_says(o.clack, path, env); old = clack_says(o.old, path, env) if o.old and c != 'ok' and said[b[0]][0] == 'ok' else ''
            if c == 'ok': passed.append(b)
            os.remove(path); rows.append((b, said[b[0]], c, old))
        got = clack_runs(o.clack, tmp, str(n), passed, env) if passed else {}
        return rows, out, got
    try:
        from collections import deque
        waiting = deque(); it = enumerate(batches()); more = True
        while more or waiting:
            while more and len(waiting) < jobs * 2:
                try: n, b = next(it); waiting.append(pool.submit(job, n, b))
                except StopIteration: more = False
            if not waiting: break
            rows, out, got = waiting.popleft().result()
            for b, (code, msg), c, old in rows:
                key = b[0]; kind = 'ok' if code == 'ok' else 'own' if code in OWNERSHIP or code in ('lifetime', 'clone') else 'type'
                if kind == 'own' and 'not declared as mutable' in msg: kind = 'type'
                ran = got.get(key, ''); refused = c != 'ok' or ran.startswith('build:')
                count['all'] += 1; count[f'rustc {kind}, Clack {"refuses" if refused else "accepts"}'] += 1
                if c.startswith('crash'): wrong.append((key, 'the compiler crashed', b))
                elif kind == 'own' and not refused: wrong.append((key, f'rustc refuses it ({code} {msg}), Clack accepts it', b))
                elif not refused and re.search(r'exit -?\d+: (?!panic)', ran): wrong.append((key, ran, b))
                elif kind == 'ok' and not refused and ran != out[key]: wrong.append((key, f'prints {ran!r}, rustc {out[key]!r}', b))
                elif kind == 'ok' and refused: classes[(c if c != 'ok' else ran, 'also refused by the older compiler' if old and old != 'ok' else 'accepted by the older compiler' if old else '')].append((key, b))
                elif kind == 'type' and not refused: notes[code].append((key, b))
        print('  '.join(f'{k}: {v}' for k, v in sorted(count.items())))
        for (c, old), ks in sorted(classes.items(), key=lambda x: -len(x[1])):
            print(f'valid but refused, {len(ks)}: {c}{" (" + old + ")" if old else ""}')
            for k, _ in ks[:o.show if o.full or o.only else 0]: print('    ', k)
        for k, why, b in wrong[:40]: print('WRONG', k, why)
        if len(wrong) > 40: print(f'... and {len(wrong) - 40} more')
        if o.keep:
            os.makedirs(o.keep, exist_ok=True)
            with open(f'{o.keep}/report.txt', 'w') as f:
                for k, why, b in wrong: f.write(f'WRONG\t{k}\t{why}\n')
                for (c, old), ks in classes.items():
                    for k, _ in ks: f.write(f'REFUSED\t{k}\t{c}\t{old}\n')
                for c, ks in notes.items():
                    for k, _ in ks: f.write(f'TYPE\t{k}\t{c}\n')
            for k, why, b in wrong[:400] + [(k, '', b) for ks in classes.values() for k, b in ks[:20]]:
                for rust in (0, 1): open(f'{o.keep}/{k.replace("/", "-")}.{"rs" if rust else "cl"}', 'w').write(whole([b], rust, True)[0])
        print('ok  ' if not wrong else 'FAIL', f'{count["all"]} programs: what rustc refuses for ownership Clack refuses, and what Clack accepts is clean and prints the same')
        bad = bool(wrong)
    finally: pool.shutdown(cancel_futures=True); shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(bad)
if __name__ == '__main__': main()
