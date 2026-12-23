#!/usr/bin/env python3
"""Programs about who has which value: copies, moves, parts of things, and changes that come after or in between.

Clack leaves out a copy when nothing can tell the difference. Each program here is worked out in Python at the same time, where every
copy is made, and has to print the same: `gen_copies.py CLACK [--programs N] [--seed S] [--asan]`. A program that the borrow checker
refuses is counted, not an error."""
import argparse, concurrent.futures, copy, os, random, subprocess, sys, tempfile

PRELUDE = '''struct S { name: String, list: Vec<String>, n: i64 }
struct B { s: S, t: (String, i64) }
struct H { v: &mut Vec<String> }
struct W { h: H }
fn show(a: String, n: i64) { println!("{} {}", a, n); }
fn two(a: String, b: String) { println!("{} {}", a, b); }
fn same(a: String) -> String { a }
fn pick(v: &Vec<String>, i: usize) -> String { v[i % v.len()] }
fn wipe(v: &mut Vec<String>) -> i64 { v.clear(); v.push(format!("wiped out {}", 1)); 7 }
fn keep(a: String, v: &mut Vec<String>) -> String { v.clear(); v.push(format!("instead of {}", 2)); a }
fn held(a: String, h: H) { h.v.clear(); h.v.push(format!("through h {}", 3)); println!("{}", a); }
fn deep(a: String, w: W) -> String { w.h.v.clear(); w.h.v.push(format!("through w {}", 4)); a }
fn grow(s: S) -> S { let mut t = s; t.name.push_str(" grown"); t.list.push(t.name); t }
impl S {
    fn tag(&self, n: i64) -> String { format!("{}/{}", self.name, n) }
    fn first(&self) -> String { self.list[0] }
    fn change(&mut self, a: String) -> String { self.name = format!("changed {}", self.n); self.list.clear(); self.list.push(format!("list of {}", a.len())); a }
    fn into(self, n: i64) -> String { println!("into {}", n); self.name }
}
'''
def wipe(v): v[:] = ['wiped out 1']; return 7
def keep(a, v): v[:] = ['instead of 2']; return a
def held(a, v, out): v[:] = ['through h 3']; out.append(a)
def deep(a, v): v[:] = ['through w 4']; return a

class Gen:
    """Every piece is (text, how to work it out). `vars`: name -> (type, can change). What was moved away is taken out of it."""
    def __init__(g, seed): g.r = random.Random(seed); g.k = 0; g.scopes = [{}]; g.loops = 0; g.outer = 0; g.locked = set()
    def new(g, p): g.k += 1; return f'{p}{g.k}'
    def names(g, t, mut=False): return [n for s in g.scopes for n, (ty, m, _) in s.items() if ty == t and (m or not mut) and n not in g.locked and g.scope_of(n) is s]
    def scope_of(g, n): return next((s for s in reversed(g.scopes) if n in s), None)
    def fresh_text(g):
        n = g.r.randint(0, 99); w = g.r.choice(['some words', 'another line', 'a longer text than before', 'x'])
        return f'format!("{w} {{}}", {n})', lambda e, n=n, w=w: f'{w} {n}'
    def index(g, t, get):
        k = g.r.randint(0, 4)
        return ('0', lambda e: 0) if g.r.random() < .4 else (f'{k} % {t}.len()', lambda e: k % len(get(e)))
    def lists(g, mut=False):
        out = [(n, lambda e, n=n: e[n]) for n in g.names('list', mut)]
        out += [(f'{n}.list', lambda e, n=n: e[n]['list']) for n in g.names('S', mut)]
        out += [(f'{n}.s.list', lambda e, n=n: e[n]['s']['list']) for n in g.names('B', mut)]
        out += [(f'{n}.v', lambda e, n=n: e[n][0]) for n in g.names('H')]
        out += [(f'{n}.h.v', lambda e, n=n: e[n][0]) for n in g.names('W')]
        return out
    def parts(g):
        """Places inside something: reading one gives a copy."""
        out = [(f'{n}.name', lambda e, n=n: e[n]['name']) for n in g.names('S')]
        out += [(f'{n}.s.name', lambda e, n=n: e[n]['s']['name']) for n in g.names('B')] + [(f'{n}.t.0', lambda e, n=n: e[n]['t'][0]) for n in g.names('B')]
        out += [(f'{n}.0', lambda e, n=n: e[n][0]) for n in g.names('pair')]
        for t, get in g.lists():
            i, at = g.index(t, get); out.append((f'{t}[{i}]', lambda e, get=get, at=at: get(e)[at(e)]))
            if g.r.random() < .3: out.append((f'{t}.get({i}).unwrap()', lambda e, get=get, at=at: get(e)[at(e)]))
        return out
    def movable(g): return [n for n in g.names('text') if any(n in s for s in g.scopes[g.outer:])]
    def effect(g):
        """A block that changes something and gives a number."""
        r, k = g.r, g.r.randint(0, 9); how = r.random(); ls = g.lists(True); ts = g.names('text', True)
        if ls and how < .5:
            t, get = r.choice(ls); x, xv = g.fresh_text()
            def run(e): v = get(e); v[:] = [xv(e)]; return k
            return f'{{ {t}.clear(); {t}.push({x}); {k} }}', run
        if ts:
            n = r.choice(ts); x, xv = g.fresh_text()
            def run(e): e[n] = xv(e); return k
            return f'{{ {n} = {x}; {k} }}', run
        return str(k), lambda e: k
    def text(g, d=0):
        r, how = g.r, g.r.random(); ps = g.parts()
        if ps and how < .34: return r.choice(ps)
        if how < .46 and g.movable():
            n = r.choice(g.movable()); del g.scope_of(n)[n]
            return n, lambda e: e[n]
        if how < .5 and g.names('text'): n = r.choice(g.names('text')); return f'{n}.clone()', lambda e: e[n]
        if d > 2: return g.fresh_text()
        if how < .62:
            n = g.new('b'); x, xv = g.text(d + 1); q, qv = (g.effect() if r.random() < .3 else (None, None)); y = r.choice(['', 'unsafe '])
            after = f' let q = {q};' if q else ''
            def run(e):
                v = xv(e)
                if qv: qv(e)
                return v
            return f'{y}{{ let {n} = {x};{after} {n} }}', run
        if how < .7:
            c = r.random() < .5; a, av = g.guarded(d); b, bv = g.guarded(d); ls = g.lists()
            t, get = r.choice(ls) if ls else ('"ab"', lambda e: 'ab')
            return f'if {t}.len() {"<" if c else ">"} 2 {{ {a} }} else {{ {b} }}', lambda e: av(e) if (len(get(e)) < 2 + 0 if c else len(get(e)) > 2) else bv(e)
        if how < .76 and g.lists():
            t, get = r.choice(g.lists()); n = g.new('q'); k = r.randint(0, 3)
            return f'match {t}.get({k}) {{ Some({n}) => {n}, None => "none".to_string() }}', lambda e: get(e)[k] if k < len(get(e)) else 'none'
        if how < .8 and g.lists(): t, get = r.choice(g.lists()); k = r.randint(0, 3); return f'pick(&{t}, {k})', lambda e: get(e)[k % len(get(e))]
        if how < .85: x, xv = g.text(d + 1); return f'same({x})', xv
        if how < .89 and g.names('S'): n = r.choice(g.names('S')); q, qv = g.effect(); return f'{n}.tag(3)', lambda e: f"{e[n]['name']}/3"
        if how < .92 and g.names('S'): n = r.choice(g.names('S')); return f'{n}.first()', lambda e: e[n]['list'][0]
        if how < .96 and g.lists(True): x, xv = g.text(d + 1); t, get = r.choice(g.lists(True)); return f'keep({x}, &mut {t})', lambda e: keep(xv(e), get(e))
        x, xv = g.text(d + 1); return f'format!("<{{}}>", {x})', lambda e: f'<{xv(e)}>'
    def guarded(g, d):
        """In one branch nothing may be moved away, as the other does not know."""
        was = g.outer; g.outer = len(g.scopes); x = g.text(d + 1); g.outer = was; return x
    def let(g, t, x, xv, mut):
        n = g.new({'text': 's', 'list': 'v', 'S': 'p', 'B': 'b', 'pair': 't', 'H': 'h', 'W': 'w', 'int': 'n', 'ints': 'a', 'map': 'm', 'opt': 'o'}[t]) if g.r.random() > .12 or not g.names(t) else g.r.choice(g.names(t))
        if t not in ('H', 'W') and any(n in s for s in g.scopes[:-1]): n = g.new('z')  # another meaning only in its own block, or Python's names mix
        g.scopes[-1][n] = (t, mut, None)
        def run(e): e[n] = xv(e)
        return f'let {"mut " if mut else ""}{n} = {x};', run
    def list_(g):
        xs = [g.text(2) for _ in range(g.r.randint(1, 3))]
        return 'vec![' + ', '.join(x for x, _ in xs) + ']', lambda e: [v(e) for _, v in xs]
    def struct(g):
        x, xv = g.text(1); l, lv = g.list_(); q, qv = g.effect()
        def run(e): a = xv(e); b = lv(e); return {'name': a, 'list': b, 'n': qv(e)}
        return f'S {{ name: {x}, list: {l}, n: {q} }}', run
    def show(g):
        ps = g.parts() + [(n, lambda e, n=n: e[n]) for n in g.names('text')]
        ls = g.lists()
        if ls and g.r.random() < .3: t, get = g.r.choice(ls); return f'println!("{{:?}}", {t});', lambda e: g.say(e, '[' + ', '.join('"' + x + '"' for x in get(e)) + ']')
        if g.names('text') and g.r.random() < .3: n = g.r.choice(g.names('text')); return f'println!("{{{n}}}");', lambda e: g.say(e, e[n])
        if not ps: return 'println!("-");', lambda e: g.say(e, '-')
        x, xv = g.r.choice(ps); return f'println!("{{}}", {x});', lambda e: g.say(e, xv(e))
    @staticmethod
    def say(e, s): e['out'].append(s)
    def stmt(g, d):
        r, how = g.r, g.r.random()
        if how < .2: x, xv = g.text(); return g.let('text', x, xv, r.random() < .5)
        if how < .26: x, xv = g.list_(); return g.let('list', x, xv, True)
        if how < .31: x, xv = g.struct(); return g.let('S', x, xv, r.random() < .7)
        if how < .34:
            x, xv = g.struct(); y, yv = g.text(1); q, qv = g.effect()
            def run(e): a = xv(e); b = yv(e); return {'s': a, 't': (b, qv(e))}
            return g.let('B', f'B {{ s: {x}, t: ({y}, {q}) }}', run, True)
        if how < .37:
            x, xv = g.text(1); q, qv = g.effect()
            def run(e): a = xv(e); return (a, qv(e))
            return g.let('pair', f'({x}, {q})', run, False)
        if how < .44: return g.show()
        if how < .5:
            x, xv = g.text(1); q, qv = g.effect()
            def run(e): a = xv(e); g.say(e, f'{a} {qv(e)}')
            return f'show({x}, {q});', run
        if how < .54:
            x, xv = g.text(1); y, yv = g.text(1)
            def run(e): a = xv(e); g.say(e, f'{a} {yv(e)}')
            return f'two({x}, {y});', run
        ls = g.lists(True)
        if how < .74 and ls:
            t, get = r.choice(ls); what = r.choice(['push', 'push', 'insert', 'set', 'clear', 'remove', 'resize', 'wipe', 'swap']); x, xv = g.text(1)
            if what == 'push': return f'{t}.push({x});', lambda e: get(e).append(xv(e))
            if what == 'insert':
                def run(e): v = xv(e); get(e).insert(0, v)
                return f'{t}.insert(0, {x});', run
            if what == 'set':
                i, at = g.index(t, get)
                if i != '0': x, xv = g.fresh_text()  # Clack works out the index before the value, which may make the list shorter
                def run(e): v = xv(e); get(e)[at(e)] = v
                return f'{t}[{i}] = {x};', run
            if what == 'clear':
                def run(e): v = xv(e); get(e)[:] = [v]
                n = g.new('c'); return f'let {n} = {x}; {t}.clear(); {t}.push({n});', run
            if what == 'remove':
                n = g.new('c')
                def run(e): g.say(e, get(e).pop(0)) if len(get(e)) > 1 else None
                return f'if {t}.len() > 1 {{ let {n} = {t}.remove(0); println!("{{}}", {n}); }}', run
            if what == 'resize':
                k = r.randint(1, 4)
                def run(e): v = xv(e); l = get(e); l[k:] = []; l.extend([v] * (k - len(l)))
                return f'{t}.resize({k}, {x});', run
            if what == 'swap': return f'{t}.swap(0, 1 % {t}.len());', lambda e: get(e).__setitem__(slice(0, 1 + 1 % len(get(e))), get(e)[:1 + 1 % len(get(e))][::-1])
            return f'wipe(&mut {t});', lambda e: wipe(get(e))
        ts, ss = g.names('text', True), g.names('S', True)
        if how < .8 and ts:
            n = r.choice(ts); x, xv = g.text(1)
            if n not in (g.scope_of(n) or {}): return f'println!("-");', lambda e: g.say(e, '-')
            if r.random() < .4: return f'{n}.push_str(&{x});' if not x.startswith(('if', 'match')) else f'{n}.push_str(&same({x}));', lambda e: (lambda v: e.__setitem__(n, e[n] + v))(xv(e))
            return f'{n} = {x};', lambda e: e.__setitem__(n, xv(e))
        if how < .86 and ss:
            n = r.choice(ss); x, xv = r.choice(g.parts())
            def run(e):
                a = xv(e); s = e[n]; s['name'] = f"changed {s['n']}"; s['list'][:] = [f'list of {len(a)}']; g.say(e, a)
            return f'println!("{{}}", {n}.change({x}));', run
        if how < .9 and g.names('list', True):
            v = r.choice(g.names('list', True)); h, w = g.new('h'), g.new('w'); x, xv = g.fresh_text()
            kind = r.choice(['held', 'deep', 'part', 'wide'])
            def run(e):
                l = e[v]; a = l[0]; b = xv(e)
                if kind == 'held': held(a, l, e['out'])
                elif kind == 'deep': g.say(e, deep(a, l))
                else: l[:] = [b]; g.say(e, a)
            text = {'held': f'let {h} = H {{ v: &mut {v} }}; held({h}.v[0], {h});',
                    'deep': f'let {w} = W {{ h: H {{ v: &mut {v} }} }}; println!("{{}}", deep({w}.h.v[0], {w}));',
                    'part': f'let {h} = H {{ v: &mut {v} }}; let {w} = {h}.v[0]; {v}.clear(); {v}.push({x}); println!("{{}}", {w});',
                    'wide': f'let {h} = W {{ h: H {{ v: &mut {v} }} }}; let {w} = {h}.h.v[0]; {h}.h.v.clear(); {h}.h.v.push({x}); println!("{{{w}}}");'}[kind]
            return text, run
        if d < 2 and how < .94: return g.more(d)
        if d < 2 and how < .985: return g.loop(d) if r.random() < .6 else g.inner(d)
        return g.show()
    def body(g, n, d):
        out = [g.stmt(d) for _ in range(n)]
        def run(e):
            for _, f in out: f(e)
        return [t for t, _ in out], run
    def number(g, d=0):
        r, how = g.r, g.r.random(); ns = g.names('ints')
        if ns and how < .5: n = r.choice(ns); k = r.randint(0, 4); return f'{n}[{k} % {n}.len()]', lambda e: e[n][k % len(e[n])]
        if ns and how < .6: n = r.choice(ns); return f'({n}.len() as i64)', lambda e: len(e[n])
        if d < 2 and how < .8: a, av = g.number(d + 1); b, bv = g.number(d + 1); return f'({a} + {b})', lambda e: av(e) + bv(e)
        k = r.randint(0, 9); return str(k), lambda e: k
    def more(g, d):
        """Lists of numbers, maps, options, and what is taken out of them."""
        r = g.r; what = r.choice(['ints', 'ints', 'on ints', 'on ints', 'on ints', 'map', 'on map', 'on map', 'opt', 'on opt', 'each', 'each', 'into', 'grow', 'keys'])
        if what == 'ints' or (what == 'on ints' and not g.names('ints', True)):
            xs = [g.number() for _ in range(r.randint(1, 4))]
            return g.let('ints', 'vec![' + ', '.join(x for x, _ in xs) + ']', lambda e: [v(e) for _, v in xs], True)
        if what == 'on ints':
            n = r.choice(g.names('ints', True)); x, xv = g.number(); k = r.randint(0, 4); how = r.choice(['push', 'insert', 'set', 'add', 'resize', 'remove', 'pop', 'print', 'swap'])
            def run(e):
                l = e[n]
                if how == 'push': l.append(xv(e))
                elif how == 'insert': l.insert(k % len(l), xv(e))
                elif how == 'set': v = xv(e); l[k % len(l)] = v
                elif how == 'add': v = xv(e); l[k % len(l)] += v
                elif how == 'resize': v = xv(e); l[k + 1:] = []; l.extend([v] * (k + 1 - len(l)))
                elif how == 'remove': g.say(e, str(l.pop(k % len(l)) if len(l) > 1 else -1))
                elif how == 'pop': g.say(e, str(l.pop() if len(l) > 1 else -1))
                elif how == 'swap': i, j = 0, k % len(l); l[i], l[j] = l[j], l[i]
                else: g.say(e, f'{l} {xv(e)}')
            i = f'{k} % {n}.len()'
            return {'push': f'{n}.push({x});', 'insert': f'{n}.insert({i}, {x});', 'set': f'{n}[{i}] = {x};', 'add': f'{n}[{i}] += {x};', 'resize': f'{n}.resize({k + 1}, {x});', 'swap': f'{n}.swap(0, {i});',
                    'remove': f'println!("{{}}", if {n}.len() > 1 {{ {n}.remove({i}) }} else {{ -1 }});', 'pop': f'println!("{{}}", if {n}.len() > 1 {{ {n}.pop().unwrap() }} else {{ -1 }});',
                    'print': f'println!("{{{n}:?}} {{}}", {x});'}[how], run
        if what == 'map' or (what in ('on map', 'keys') and not g.names('map', True)):
            x, xv = g.text(1); n = g.new('m'); g.scopes[-1][n] = ('map', True, None)
            return f'let mut {n}: Map<String, String> = Map::new(); {n}.insert("k", {x});', lambda e: e.__setitem__(n, {'k': xv(e)})
        if what == 'on map':
            n = r.choice(g.names('map', True)); k, q = r.choice('kjl'), r.choice('kjl'); how = r.choice(['copy', 'put', 'find', 'gone'])
            if how == 'put': x, xv = g.text(1); return f'{n}.insert("{q}", {x});', lambda e: e[n].__setitem__(q, xv(e))
            if how == 'copy': return f'if {n}.contains_key("{k}") {{ {n}.insert("{q}", {n}.get("{k}").unwrap()); }}', lambda e: e[n].__setitem__(q, e[n][k]) if k in e[n] else None
            if how == 'find':
                y, t = g.new('y'), g.new('x')
                def run(e): g.say(e, e[n].get(k, 'nothing')); e[n]['k'] = 'put after'
                return f'let {t} = match {n}.get("{k}") {{ Some({y}) => {y}, None => "nothing".to_string() }}; {n}.insert("k", "put after"); println!("{{}}", {t});', run
            def run(e): e[n].pop(k, None); g.say(e, str(len(e[n])))
            return f'{n}.remove("{k}"); println!("{{}}", {n}.len());', run
        if what == 'keys':
            n = r.choice(g.names('map', True)); a, b = g.new('k'), g.new('w')
            return f'for ({a}, {b}) in &{n} {{ println!("{{}}={{}}", {a}, {b}); }}', lambda e: [g.say(e, f'{x}={y}') for x, y in e[n].items()]
        if what == 'opt' or (what == 'on opt' and not [n for n in g.names('opt') if any(n in s for s in g.scopes[g.outer:])]):
            x, xv = g.text(1); none = r.random() < .2; n = g.new('o'); g.scopes[-1][n] = ('opt', False, None)
            return f'let {n}: Option<String> = {"None" if none else f"Some({x})"};', lambda e: e.__setitem__(n, None if none else xv(e))
        if what == 'on opt':
            n = r.choice([n for n in g.names('opt') if any(n in s for s in g.scopes[g.outer:])]); y = g.new('y'); q, qv = g.effect(); del g.scope_of(n)[n]
            def run(e): v = e[n]; g.say(e, f'{v} {qv(e)}' if v is not None else 'none')
            return r.choice([f'match {n} {{ Some({y}) => {{ let r = {q}; println!("{{}} {{}}", {y}, r); }}, None => println!("none") }}',
                             f'if let Some({y}) = {n} {{ let r = {q}; println!("{{{y}}} {{r}}"); }} else {{ println!("none"); }}']), run
        if what == 'each' and g.lists():
            t, get = r.choice(g.lists()); y, z = g.new('y'), g.new('z'); how = r.choice(['copy', 'index', 'skip'])
            def run(e):
                for i, v in enumerate(list(get(e))):
                    if how == 'skip' and i == 0: continue
                    g.say(e, f'{i}:{v}' if how == 'index' else v)
            return {'copy': f'for {y} in &{t} {{ let {z} = {y}; println!("{{}}", {z}); }}', 'index': f'for ({z}, {y}) in {t}.iter().enumerate() {{ println!("{{}}:{{}}", {z}, {y}); }}',
                    'skip': f'let mut {z} = 0; for {y} in {t}.iter() {{ {z} += 1; if {z} == 1 {{ continue; }} println!("{{{y}}}"); }}'}[how], run
        mine = [n for n in g.names('S') if any(n in s for s in g.scopes[g.outer:])]
        if what in ('into', 'grow') and mine:
            n = r.choice(mine); del g.scope_of(n)[n]
            if what == 'into':
                q, qv = g.effect()
                def run(e): v = e[n]['name']; k = qv(e); g.say(e, f'into {k}'); g.say(e, v)
                return f'println!("{{}}", {n}.into({q}));', run
            def run(e): s = copy.deepcopy(e[n]); s['name'] += ' grown'; s['list'].append(s['name']); return s
            return g.let('S', f'grow({n})', run, True)
        return g.show()
    def inner(g, d):
        g.scopes.append({}); was = g.outer; g.outer = len(g.scopes) - 1; ts, f = g.body(g.r.randint(2, 4), d + 1); g.scopes.pop(); g.outer = was
        return '{ ' + ' '.join(ts) + ' }', f
    def loop(g, d):
        """Counters and lists that are filled, which `--release` does in its own way, next to everything else."""
        r = g.r; i, n, v, s = g.new('i'), g.new('n'), g.new('f'), g.new('s'); times, base = r.randint(0, 4), r.randint(0, 9)
        lines, runs = [], []
        for _ in range(r.randint(1, 4)):
            what = r.choice(['count', 'fill', 'write n', 'write v', 'shadow', 'if', 'write i'])
            if what == 'count': lines.append(f'{n} += 1;'); runs.append(lambda e: e.__setitem__(n, e[n] + 1))
            elif what == 'fill': lines.append(f'{v}.push({i} * 2);'); runs.append(lambda e: e[v].append(e[i] * 2))
            elif what == 'write n': lines.append(f'{s}.push_str(&format!("{{{n}}} "));'); runs.append(lambda e: e.__setitem__(s, e[s] + f'{e[n]} '))
            elif what == 'write v': lines.append(f'{s}.push_str(&format!("{{{v}:?}} "));'); runs.append(lambda e: e.__setitem__(s, e[s] + f'{e[v]} '))
            elif what == 'write i': lines.append(f'{s}.push_str(&format!("{{}}", {i} + {n}));'); runs.append(lambda e: e.__setitem__(s, e[s] + str(e[i] + e[n])))
            elif what == 'shadow': lines.append(f'{{ let mut {v}: Vec<i64> = Vec::new(); {v}.push({i}); }}'); runs.append(lambda e: None)
            else: lines.append(f'if {i} % 2 == 0 {{ {n} += 3; }}'); runs.append(lambda e: e.__setitem__(n, e[n] + 3 * (e[i] % 2 == 0)))
        g.scopes.append({}); was = g.outer; g.outer = len(g.scopes) - 1
        more, mv = g.body(r.randint(0, 2), d + 1); g.scopes.pop(); g.outer = was
        def run(e):
            e[n], e[v], e[s] = base, [], ''
            for k in range(times):
                e[i] = k
                for f in runs: f(e)
                mv(e)
            g.say(e, f'{e[n]} {e[v]} {e[s]}')
        return f'let mut {n}: i64 = {base}; let mut {v}: Vec<i64> = Vec::new(); let mut {s} = String::new(); for {i} in 0..{times} {{ ' + ' '.join(lines + more) + f' }} println!("{{}} {{:?}} {{}}", {n}, {v}, {s});', run

def program(seed, skip=()):
    """`skip`: statements to leave out, as (function, number), to find the few that matter."""
    g = Gen(seed); fns, out = [], []
    for k in range(3):
        g.scopes = [{}]; g.outer = 0
        first = [g.let('list', *g.list_(), True), g.let('text', *g.fresh_text(), True), g.let('S', *g.struct(), True)]
        all_ = first + [g.stmt(0) for _ in range(7)]; env = {'out': []}
        kept = [s for i, s in enumerate(all_) if (k, i) not in skip]
        for _, f in kept: f(env)
        env['out'].append('.'); out += env['out']
        fns.append(f'fn f{k}() {{\n    ' + '\n    '.join(t for t, _ in kept) + '\n    println!(".");\n}\n')
    return PRELUDE + ''.join(fns) + 'fn main() { f0(); f1(); f2(); }\n', '\n'.join(out) + '\n'

def reduced(job):
    clack, seed, asan, keep_in = job; skip = set(); said = None
    for k in range(3):
        for i in reversed(range(10)):
            try: got = check((clack, seed, asan, keep_in), skip | {(k, i)})
            except (KeyError, IndexError, TypeError): continue
            if got[1] == 'BAD' and 'does not build' not in got[2]: skip |= {(k, i)}; said = got
    check(job, skip)
    return (said or check(job, skip))[2] + '\n' + program(seed, skip)[0][len(PRELUDE):]

def check(job, skip=()):
    clack, seed, asan, keep_in = job
    source, want = program(seed, skip)
    path = os.path.join(keep_in, f'c{seed}.cl'); open(path, 'w').write(source)
    env = dict(os.environ, CLACK_CACHE_DIR=os.path.join(keep_in, 'cache'), ASAN_OPTIONS='detect_leaks=0')
    ways = [([], env), (['--release'], env)]
    if asan: ways += [([], dict(env, CC=asan)), (['--release'], dict(env, CC=asan))]
    for flags, e in ways:
        out = path[:-3]
        made = subprocess.run([clack, 'build', '--no-cache', *flags, '-o', out, path], capture_output=True, text=True, env=e)
        if made.returncode:
            if not flags and 'CC' not in e and 'error[CL' in made.stderr: return seed, 'refused', made.stderr.split('\n')[0]
            return seed, 'BAD', f'does not build {flags}: {made.stderr[:600]}'
        ran = subprocess.run([out], capture_output=True, text=True, env=e, errors='replace')
        if ran.stdout != want or ran.returncode or ran.stderr:
            a, b = want.split('\n'), ran.stdout.split('\n'); at = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), -1)
            return seed, 'BAD', f'{flags} {"asan" if "CC" in e else ""} exit {ran.returncode}, line {at + 1}: expected {a[at]!r}, printed {b[at] if at < len(b) else ""!r} {ran.stderr[:300]}'
    for f in (path, path[:-3]): os.path.exists(f) and os.remove(f)
    subprocess.run(['rm', '-rf', path[:-3] + '.dSYM'])
    return seed, 'ok', ''

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('clack'); ap.add_argument('--programs', type=int, default=60); ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--asan', default=''); ap.add_argument('--keep'); ap.add_argument('--why', action='store_true'); ap.add_argument('--reduce', action='store_true'); ap.add_argument('--least', type=float, default=.5)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        where = a.keep or tmp; os.makedirs(where, exist_ok=True); count = {}
        with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool:
            for seed, how, said in pool.map(check, [(os.path.abspath(a.clack), a.seed + i, a.asan, where) for i in range(a.programs)]):
                count[how] = count.get(how, 0) + 1
                if how == 'BAD' or (how == 'refused' and a.why): print(seed, how, reduced((os.path.abspath(a.clack), seed, a.asan, where)) if a.reduce and how == 'BAD' else said, flush=True)
        print(', '.join(f'{n} {how}' for how, n in sorted(count.items())))
        sys.exit(bool(count.get('BAD')) or count.get('ok', 0) < a.programs * a.least)
