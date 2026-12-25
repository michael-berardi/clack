#!/usr/bin/env python3
"""References that are handed on in every way, and whose owner ends or changes while they are still used: rustc's verdict beside clack's.
Usage: gen_lent.py path/to/clack [--full] [--count N] [--seed N] [--jobs N] [--keep FOLDER] [--only PATTERN]. What clack accepts runs with the address
sanitizer, which also writes over what is freed. A program fails the test when it reads what is gone (GONE) or prints another thing than
rustc's (WRONG). Clack takes some programs that rustc refuses, as it makes a copy of a text there (`copied`): they may print what was
there, and nothing else. What it refuses and rustc accepts is counted, and named with --full."""
import concurrent.futures, os, pathlib, random, re, subprocess, sys, tempfile
clack = os.path.abspath(sys.argv[1]); full = '--full' in sys.argv
def option(name, other): return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else other
jobs = int(option('--jobs', '6'))
# name: (type of the owner, how it is made, the reference, its type, how the owner is changed)
SOURCES = {
 'whole':    ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', '&o', 'String', 'o.push_str("x")'),
 'text':     ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.as_str()', 'str', 'o.clear()'),
 'part':     ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', '&o[1..]', 'str', 'o.clear()'),
 'trim':     ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.trim()', 'str', 'o.push_str("x")'),
 'split':    ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.split(' ').next().unwrap()", 'str', 'o.clear()'),
 'trim_fn': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.trim_start_matches(|c: char| c == 'a')", 'str', 'o.clear()'),
 'trim_end_fn': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.trim_end_matches(|c: char| c == '1')", 'str', 'o.clear()'),
 'strip_fn': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.strip_prefix(|c: char| c == 'a').unwrap()", 'str', 'o.clear()'),
 'strip': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.strip_prefix("ab ").unwrap()', 'str', 'o.clear()'),
 'split_fn': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.split(|c: char| c == ' ').last().unwrap()", 'str', 'o.clear()'),
 'words': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.split_whitespace().nth(1).unwrap()', 'str', 'o.clear()'),
 'lines': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.lines().next().unwrap()', 'str', 'o.clear()'),
 'once': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.split_once(' ').unwrap().1", 'str', 'o.clear()'),
 'rsplit': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.rsplitn(2, ' ').next().unwrap()", 'str', 'o.clear()'),
 'split_at': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.split_at(3).1', 'str', 'o.clear()'),
 'chars': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', '{ let mut i = o.chars(); i.next(); i.as_str() }', 'str', 'o.clear()'),
 'chars_back': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', '{ let mut i = o.chars(); i.next(); let mut j = i.clone(); j.next_back(); let t = j.as_str(); t }', 'str', 'o.clear()'),
 'joined': ('String', '["ab", "cdefghijklmnopqrstuvwxyz1"].join(" ")', "o.trim_matches(|c: char| c == 'a')", 'str', 'o.clear()'),
 'replaced': ('String', '"ab_cdefghijklmnopqrstuvwxyz1".replace("_", " ")', "o.strip_suffix(|c: char| c == '1').unwrap()", 'str', 'o.clear()'),
 'get_part': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', 'o.get(1..).unwrap()', 'str', 'o.clear()'),
 'matched': ('String', 'format!("ab cdefghijklmnopqrstuvwxyz{}", 1)', "o.matches(|c: char| c == 'b').next().unwrap()", 'str', 'o.clear()'),
 'element':  ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', '&o[0]', 'String', 'o.clear()'),
 'get':      ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', 'o.get(1).unwrap()', 'String', 'o.push(String::new())'),
 'first':    ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', 'o.first().unwrap()', 'String', 'o.remove(0)'),
 'iter':     ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', 'o.iter().next().unwrap()', 'String', 'o.truncate(0)'),
 'find':     ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', 'o.iter().find(|x| x.len() == 27).unwrap()', 'String', 'o.clear()'),
 'max':      ('Vec<String>', 'vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1), format!("bcdefghijklmnopqrstuvwxyza{}", 2)]', 'o.iter().max_by_key(|x| x.len()).unwrap()', 'String', 'o.clear()'),
 'number':   ('Vec<i64>', 'vec![1, 2, 3]', '&o[1]', 'i64', 'o.push(4)'),
 'slice':    ('Vec<i64>', 'vec![1, 2, 3]', '&o[1..]', '[i64]', 'o.push(4)'),
 'field':    ('P', 'P { s: format!("abcdefghijklmnopqrstuvwxyz{}", 1), v: vec![1] }', '&o.s', 'String', 'o.s = String::new()'),
 'method':   ('P', 'P { s: format!("abcdefghijklmnopqrstuvwxyz{}", 1), v: vec![1] }', 'o.name()', 'str', 'o.grow()'),
 'value':    ('HashMap<String, String>', 'HashMap::from([("k".to_string(), format!("abcdefghijklmnopqrstuvwxyz{}", 1))])', 'o.get("k").unwrap()', 'String', 'o.clear()'),
 'keyed':    ('HashMap<String, String>', 'HashMap::from([("k".to_string(), format!("abcdefghijklmnopqrstuvwxyz{}", 1))])', '&o["k"]', 'String', 'o.remove("k")'),
 'values':   ('HashMap<String, String>', 'HashMap::from([("k".to_string(), format!("abcdefghijklmnopqrstuvwxyz{}", 1))])', 'o.values().next().unwrap()', 'String', 'o.clear()'),
 'as_ref':   ('Option<String>', 'Some(format!("abcdefghijklmnopqrstuvwxyz{}", 1))', 'o.as_ref().unwrap()', 'String', 'o.take()'),
 'as_deref': ('Option<String>', 'Some(format!("abcdefghijklmnopqrstuvwxyz{}", 1))', 'o.as_deref().unwrap()', 'str', 'o = None'),
 'boxed':    ('Box<String>', 'Box::new(format!("abcdefghijklmnopqrstuvwxyz{}", 1))', '&*o', 'String', 'o = Box::new(String::new())'),
 'thing':    ('Vec<P>', 'vec![P { s: format!("t{}", 1), v: vec![1] }, P { s: format!("u{}", 2), v: vec![2] }]', '&o[1]', 'P', 'o.clear()'),
 'found':    ('Vec<P>', 'vec![P { s: format!("t{}", 1), v: vec![1] }, P { s: format!("u{}", 2), v: vec![2] }]', 'o.iter().find(|x| x.v[0] == 2).unwrap()', 'P', 'o.remove(0)'),
 'inner':    ('P', 'P { s: format!("t{}", 1), v: vec![2, 3] }', 'o.v.as_slice()', '[i64]', 'o.grow()'),
 'rows':     ('Vec<Vec<i64>>', 'vec![vec![1], vec![2, 3]]', '&o[1]', 'Vec<i64>', 'o.clear()'),
 'rows_opt': ('Option<Vec<Vec<i64>>>', 'Some(vec![vec![1], vec![2, 3]])', '&o.as_ref().unwrap()[1]', 'Vec<i64>', 'o = None'),
 'rows_max': ('Vec<Vec<i64>>', 'vec![vec![1], vec![2, 3]]', 'o.iter().max_by_key(|x| x.len()).unwrap()', 'Vec<i64>', 'o.remove(0)'),
 'rows_map': ('HashMap<String, Vec<i64>>', 'HashMap::from([("k".to_string(), vec![2, 3])])', '&o["k"]', 'Vec<i64>', 'o.clear()'),
 'array':    ('Vec<[i64; 2]>', 'vec![[1, 1], [2, 3]]', '&o[1]', '[i64; 2]', 'o.clear()'),
 'pairs':    ('Vec<(String, i64)>', 'vec![(format!("t{}", 1), 1), (format!("u{}", 2), 2)]', '&o[1]', '(String, i64)', 'o.clear()'),
 'options':  ('Vec<Option<String>>', 'vec![None, Some(format!("u{}", 2))]', '&o[1]', 'Option<String>', 'o.clear()'),
 'counted':  ('Rc<String>', 'Rc::new(format!("abcdefghijklmnopqrstuvwxyz{}", 1))', '&*o', 'String', 'o = Rc::new(String::new())'),
}
# how the reference E goes on; D is one that lasts, c a bool that is true
WAYS = {
 'as_is': 'E', 'block': '{ let t = E; t }', 'block2': '{ let t = { E }; let u = t; u }', 'if': 'if c { E } else { D }', 'else': 'if !c { D } else { let t = E; t }',
 'match': 'match c { true => E, _ => D }', 'loop': 'loop { if c { break E; } }', 'closure': '(|| E)()', 'some': 'Some(E).unwrap()', 'tuple': '(E, 1).0', 'field': 'S { r: E }.r',
 'named_field': '{ let s = S { r: E }; s.r }', 'call': 'id(E)', 'calls': 'id(id(E))', 'two': 'one_of(c, E, D)', 'list': 'vec![E][0]', 'array': '[E, D][0]', 'map': 'Some(E).map(|x| x).unwrap()',
 'into_iter': 'vec![E].into_iter().next().unwrap()', 'if_let': 'if let Some(x) = Some(E) { x } else { D }', 'guard': 'match Some(E) { Some(x) if c => x, _ => D }', 'let_else': '{ let Some(x) = Some(E) else { return }; x }',
 'or': 'None.unwrap_or(E)', 'and_then': 'Some(1).and_then(|_| Some(E)).unwrap()', 'ok': 'Ok::<_, i32>(E).unwrap()', 'method': 'S { r: E }.get()', 'pair': '{ let (a, _) = (E, 2); a }', 'try': '(|| -> Option<_> { let x = Some(E)?; Some(x) })().unwrap()',
 'unsafe': 'unsafe { E }', 'late': '{ let t; t = E; t }', 'set': '{ let mut t = D; if c { t = E; } t }', 'set_loop': '{ let mut t = D; for _ in 0..2 { t = E; } t }', 'filter': 'Some(E).filter(|_| c).unwrap_or(D)', 'cloned': 'Some(&E).cloned().unwrap()',
 'collect': '(0..1).map(|_| E).collect::<Vec<_>>()[0]', 'last': '[D, E].iter().copied().last().unwrap()', 'closure_block': '{ let f = || E; f() }', 'boxed': '*Box::new(E)', 'replace': '{ let mut k = Some(D); k.replace(E); k.unwrap() }', 'mem_replace': '{ let mut k = E; std::mem::replace(&mut k, D) }', 'mem_take': '{ let mut k = Some(E); std::mem::take(&mut k).unwrap() }',
 'swap': '{ let mut a = D; let mut b = E; std::mem::swap(&mut a, &mut b); a }', 'get_or_insert': '*None.get_or_insert(E)', 'entry': '*HashMap::new().entry(1).or_insert(E)',
 'cell': '{ let k = std::cell::RefCell::new(None); *k.borrow_mut() = Some(E); let x = k.borrow().unwrap(); x }', 'lock': '{ let k = std::sync::Mutex::new(vec![]); k.lock().unwrap().push(E); let x = k.lock().unwrap().pop(); x.unwrap() }',
 'twice': '{ let t = E; let u = &t; *u }', 'given_twice': '{ let t = E; *id2(&t) }', 'loop_name': '{ let mut t = D; for x in [E].iter() { t = *x; } t }', 'thread': 'std::thread::scope(|s| s.spawn(|| E).join().unwrap())',
 'arm_star': 'if c { let t = E; let k = &t; *k } else { D }', 'arm_named': 'if c { let t = { let k = E; k }; t } else { let q = D; q }', 'match_named': 'match c { true => { let t = E; let u = t; u } false => D }',
 'break_named': 'loop { let t = E; if c { break t; } }', 'break_star': 'loop { let t = E; let k = &t; if c { break *k; } }', 'set_named': '{ let mut t = D; for _ in 0..2 { let k = E; t = k; } t }', 'while_let': '{ let mut t = D; let mut n = Some(E); while let Some(x) = n.take() { t = x; } t }',
 'set_star': '{ let mut t = D; { let k = E; let u = &k; t = *u; } t }', 'arm_deep': 'if c { match Some(E) { Some(x) => { let y = x; y } None => D } } else { D }', 'shadow': '{ let t = E; let t = { t }; let t = t; t }', 'tuple_let': '{ let t = (D, E); let (_, x) = t; x }',
 'tuple_ref': '{ let t = (D, E); let (_, x) = &t; *x }', 'struct_let': '{ let s = S { r: E }; let S { r } = s; r }', 'struct_ref': '{ let s = S { r: E }; let S { r } = &s; *r }', 'list_iter': '{ let l = vec![D, E]; let mut t = D; for x in &l { t = *x; } t }', 'fold': '[E].iter().fold(D, |_, x| *x)',
 'reborrowed': '{ let t = E; &*t }', 'behind_two': '{ let t = E; let u = &&t; **u }', 'then_some': 'c.then_some(E).unwrap()', 'then': 'c.then(|| E).unwrap()', 'wrapped': 'wrap(E).unwrap()', 'paired': 'pair(E).0', 'generic': 'same(E)', 'generic_opt': 'some(E).unwrap()', 'by_method': 'S { r: D }.other(E)', 'xor': 'Some(E).xor(None).unwrap()', 'zip': 'Some(E).zip(Some(1)).unwrap().0', 'result': 'Some(E).ok_or(1).unwrap()',
 'map_or': 'Some(1).map_or(D, |_| E)', 'or_else': 'None.or_else(|| Some(E)).unwrap()', 'take': '{ let mut k = Some(E); k.take().unwrap() }', 'pushed': '{ let mut l = Vec::new(); l.push(E); l.pop().unwrap() }', 'max_by': '[E].iter().copied().max_by_key(|_| 1).unwrap()',
 'closure_arg': '(|x| x)(E)', 'return': '(|| { if c { return E; } D })()',
 'case': 'match (Q::A(E)) { Q::A(x) => x, Q::B => D }',
}
ENDS = {
 'scope':     'let r; { let o: O = NEW; r = WAY; } show(r);',
 'scope_mut': 'let mut r = D; show(r); { let o: O = NEW; r = WAY; } show(r);',
 'changed':   'let mut o: O = NEW; let r = WAY; CHANGE; show(r);',
 'typed':     'let mut o: O = NEW; let r: &T = WAY; CHANGE; show(r);',
 'dropped':   'let o: O = NEW; let r = WAY; drop(o); show(r);',
 'replaced':  'let mut o: O = NEW; let r = WAY; o = NEW; show(r); show_o(&o);',
 'in_field':  'let mut s = S { r: D }; { let o: O = NEW; s.r = WAY; } show(s.r);',
 'in_list':   'let mut l: Vec<&T> = vec![D]; { let o: O = NEW; l.push(WAY); } show(l[l.len() - 1]);',
 'in_option': 'let mut l: Option<&T> = None; { let o: O = NEW; l = Some(WAY); } show(l.unwrap());',
 'in_map':    'let mut l: HashMap<i32, &T> = HashMap::new(); { let o: O = NEW; l.insert(1, WAY); } show(l[&1]);',
 'in_loop':   'let mut r = D; for i in 0..3 { if i > 0 { show(r); } let o: O = NEW; r = WAY; }',
 'in_struct': 'let s; { let o: O = NEW; s = S { r: WAY }; } show(s.r);',
 'captured':  'let mut o: O = NEW; let r = WAY; let f = || show(r); CHANGE; f();',
 'moved':     'let o: O = NEW; let r = WAY; let p = o; show(r); show_o(&p);',
 'back':      'let o: O = NEW; show(back(&o, D, c));',
 'back_set':  'let o: O = NEW; show(back_set(&o, D, c));',
 'back_first': 'let o: O = NEW; let r = back_first(&o, D, c); show(r); show_o(&o);',
 'back_gone': 'let r; { let o: O = NEW; r = back_set(&o, D, c); } show(r);',
 'back_changed': 'let mut o: O = NEW; let r = back_first(&o, D, c); CHANGE; show(r);',
 'fine':      'let mut o: O = NEW; { let r = WAY; show(r); } CHANGE; show_o(&o);',
 'fine_two':  'let o: O = NEW; let r = WAY; let q = WAY; show(r); show(q); show_o(&o);',
}
PRINTS = {'chars_back': 'b cdefghijklmnopqrstuvwxyz', 'joined': 'b cdefghijklmnopqrstuvwxyz1', 'replaced': 'ab cdefghijklmnopqrstuvwxyz', 'trim_fn': 'b cdefghijklmnopqrstuvwxyz1', 'trim_end_fn': 'ab cdefghijklmnopqrstuvwxyz', 'strip_fn': 'b cdefghijklmnopqrstuvwxyz1', 'strip': 'cdefghijklmnopqrstuvwxyz1', 'split_fn': 'cdefghijklmnopqrstuvwxyz1', 'words': 'cdefghijklmnopqrstuvwxyz1', 'lines': 'ab cdefghijklmnopqrstuvwxyz1', 'once': 'cdefghijklmnopqrstuvwxyz1', 'rsplit': 'cdefghijklmnopqrstuvwxyz1', 'split_at': 'cdefghijklmnopqrstuvwxyz1', 'chars': 'b cdefghijklmnopqrstuvwxyz1', 'get_part': 'b cdefghijklmnopqrstuvwxyz1', 'matched': 'b',
 'whole': 'ab cdefghijklmnopqrstuvwxyz1', 'text': 'ab cdefghijklmnopqrstuvwxyz1', 'trim': 'ab cdefghijklmnopqrstuvwxyz1', 'part': 'b cdefghijklmnopqrstuvwxyz1', 'split': 'ab', 'get': 'bcdefghijklmnopqrstuvwxyza2', 'max': 'bcdefghijklmnopqrstuvwxyza2'}
LASTS = {'P': '&p', 'Vec<i64>': '&w', '[i64; 2]': '&a2', '(String, i64)': '&t2', 'Option<String>': '&o2', 'String': '&d', 'str': 'd.as_str()', 'i64': '&k', '[i64]': '&w[..]'}
def program(source, way, end):
    owner, new, e, t, change = SOURCES[source]; d = LASTS[t]
    plain = WAYS[way].replace('E', '\0'); way = plain.replace('D', d).replace('\0', e); inside = plain.replace('D', 'z').replace('\0', e)
    body = ENDS[end]; head = f"<'a>(o: &'a {owner}, z: &'a {t}, c: bool) -> &'a {t}"
    back = {'back': f'fn back{head} {{ {inside} }}', 'back_set': f'fn back_set{head} {{ let mut r = z; if c {{ r = {inside}; }} r }}', 'back_first': f'fn back_first{head} {{ let mut r = {inside}; if !c {{ r = z; }} r }}'}
    back = '\n'.join(f for n, f in back.items() if n + '(' in body)
    for a, b in (('NEW', new), ('WAY', way), ('CHANGE', change), (': O =', f': {owner} ='), ('&T>', f'&{t}>'), ('&T =', f'&{t} ='), ('= D;', f'= {d};'), ('o, D,', f'o, {d},'), ('r: D }', f'r: {d} }}'), ('![D]', f'![{d}]')): body = body.replace(a, b)
    return f'''use std::collections::HashMap; use std::rc::Rc;
#[derive(Debug)] struct P {{ s: String, v: Vec<i64> }}
impl P {{ fn name(&self) -> &str {{ &self.s }} fn grow(&mut self) {{ self.s.push('x'); self.v.push(1); }} }}
struct S<'a> {{ r: &'a {t} }}
impl<'a> S<'a> {{ fn get(&self) -> &'a {t} {{ self.r }} fn other(&self, x: &'a {t}) -> &'a {t} {{ x }} }}
enum Q<'a> {{ A(&'a {t}), B }}
fn id(x: &{t}) -> &{t} {{ x }}
fn id2<'a, 'b>(x: &'b &'a {t}) -> &'b &'a {t} {{ x }}
fn one_of<'a>(c: bool, a: &'a {t}, b: &'a {t}) -> &'a {t} {{ if c {{ a }} else {{ b }} }}
fn wrap(x: &{t}) -> Option<&{t}> {{ Some(x) }}
fn pair(x: &{t}) -> (&{t}, i32) {{ (x, 1) }}
fn same<X>(x: X) -> X {{ x }}
fn some<X>(x: X) -> Option<X> {{ Some(x) }}
fn show(x: &{t}) {{ println!("{{:?}}", x); }}
fn show_o(_: &{owner}) {{ println!("owner"); }}
{back}
fn main() {{ let c = std::env::args().count() > 0; let d = "lasts and lasts and lasts".to_string(); let k: i64 = 9; let w: Vec<i64> = vec![7, 8]; let a2: [i64; 2] = [7, 8]; let t2 = (d.clone(), 9i64); let o2 = Some(d.clone()); let p = P {{ s: d.clone(), v: vec![] }}; if p.v.len() + d.len() + k as usize + w.len() + a2.len() + t2.0.len() + o2.iter().count() == 0 || !c {{ return; }}
    {body}
}}
'''
work = pathlib.Path(option('--keep', None) or tempfile.mkdtemp(prefix='clack-lent.')); work.mkdir(exist_ok=True)
cc = work / 'cc'; cc.write_text(f'#!/bin/sh\nexec {os.environ.get("CC", "cc")} -fsanitize=address -fno-omit-frame-pointer "$@"\n'); cc.chmod(0o755)
env = dict(os.environ, CLACK_CACHE_DIR=str(work / 'cache'), CC=str(cc), ASAN_OPTIONS='detect_stack_use_after_return=1:max_free_fill_size=4096:free_fill_byte=85:detect_leaks=0')
THING = 'P { s: "u2", v: [2] }'
MAY = {'P { s: "lasts and lasts and lasts", v: [] }', '"lasts and lasts and lasts"', 'owner', '9', '[7, 8]', '("lasts and lasts and lasts", 9)', 'Some("lasts and lasts and lasts")'}
def out(cmd, **k):
    try: p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=120, **k); return p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired: return 'timeout', '', ''
def one(case):
    n = '-'.join(case); src = program(*case); rs, cl = work / f'{n}.rs', work / f'{n}.cl'; rs.write_text(src); cl.write_text(src)
    rc, _, err = out(['rustc', '--edition', '2021', '-A', 'warnings', '-o', str(work / f'{n}.r'), str(rs)])
    codes = sorted({w for l in err.split('\n') if l.startswith('error[') for w in [l[6:11]]})
    if rc and not (codes and all(k in ('E0505', 'E0506', 'E0499', 'E0502', 'E0503', 'E0597', 'E0515', 'E0716', 'E0373', 'E0381', 'E0382', 'E0384') for k in codes)): return n, 'no program', err.split('\n')[0]
    mc, _, merr = out([clack, 'build', '-o', str(work / f'{n}.c'), str(cl)], env=env)
    if mc not in (0, 1): verdict = 'CRASH', f'{mc}'
    elif mc: verdict = ('ok', '') if rc else ('refused', merr.split('\n')[0])
    else:
        b = out([str(work / f'{n}.c')], env=env); gone = [l for l in b[2].split('\n') if 'ERROR: AddressSanitizer' in l]
        value = {'number': '2', 'slice': '[2, 3]', 'inner': '[2, 3]', 'thing': THING, **dict.fromkeys(('rows', 'rows_opt', 'rows_max', 'rows_map', 'array'), '[2, 3]'), 'pairs': '("u2", 2)', 'options': 'Some("u2")', 'found': THING}.get(case[0]) or '"' + PRINTS.get(case[0], 'abcdefghijklmnopqrstuvwxyz1') + '"'
        if gone: verdict = 'GONE', gone[0].split('Sanitizer: ')[1].split(' ')[0]
        elif rc: verdict = ('copied', ' '.join(codes)) if b[0] == 0 and all(l in MAY or l == value for l in b[1].split('\n')[:-1]) else ('GONE', f'{b[0]} {b[1]!r}')
        else: a = out([str(work / f'{n}.r')]); verdict = ('ok', '') if a[:2] == b[:2] else ('WRONG', f'{b[0]} {b[1]!r} for {a[1]!r}')
    for x in (work / f'{n}.r', work / f'{n}.c'): x.unlink(missing_ok=True)
    return (n, *verdict)
cases = [(s, w, e) for s in SOURCES for w in WAYS for e in ENDS if re.search(option('--only', ''), f'{s}-{w}-{e}')]
if not full or '--seed' in sys.argv: random.Random(int(option('--seed', '1'))).shuffle(cases)
if not full or '--count' in sys.argv: cases = cases[:int(option('--count', '160'))]
count, bad = {}, 0
with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
    for n, what, more in pool.map(one, cases):
        count[what] = count.get(what, 0) + 1
        if what in ('GONE', 'WRONG', 'CRASH'): bad += 1
        if what in ('GONE', 'WRONG', 'CRASH') or (full and what != 'ok'): print(f'{what} {n}: {more}', flush=True)
print(('FAIL ' if bad else 'ok   ') + f'{len(cases)} references handed on: ' + ', '.join(f'{v} {k}' for k, v in sorted(count.items())))
if '--keep' not in sys.argv: subprocess.run(['rm', '-rf', str(work)])
sys.exit(bool(bad))
