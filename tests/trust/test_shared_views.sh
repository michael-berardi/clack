#!/usr/bin/env bash
# What a match or a loop binds from a shared reference is a copy of the part, so a reference into it ends with it; and nothing is
# changed through a shared reference. Every program that is refused here read freed memory, or changed a value nobody lent, when it
# was accepted.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-views.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
types='struct S { a: String, v: Vec<i64> }
struct L { n: i64, v: Vec<i64> }
impl L { fn add(&mut self) { self.n += 1; self.v.push(1); } }'
program() { printf '%s\n%s\nfn main() { %s }\n' "$types" "${2:-}" "$1" > "$tmp/p.cl"; }
refused() {  # what, error, body of main, other functions
  program "$3" "${4:-}"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1 || ! grep -q "$2" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; else echo "ok   $1"; fi
}
prints() {  # what, output, body of main, other functions
  program "$3" "${4:-}"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ') || true
  if [ "$got" = "$2 " ]; then echo "ok   $1"; else echo "FAIL $1: expected [$2], got [$got]"; exit 1; fi
}
some='let o = Some(vec![10, 20]);'
grow='for i in 0..100 { v.push(i); }'
# The first finding of the sixth review, as reported and in its other forms.
refused "elements changed by iter_mut() of a shared reference" CL3008 'let v = vec![1, 2, 3]; let mut r: &Vec<i64> = &v; for x in r.iter_mut() { *x += 10; } println!("{}", v[0]);'
refused "elements cleared by it while one is lent" CL3008 'let v = vec![vec![10, 20]]; let e: &i64 = &v[0][0]; let mut r: &Vec<Vec<i64>> = &v; for x in r.iter_mut() { x.clear(); } println!("{}", *e);'
refused "the same for a parameter" CL3008 'let v = vec![1]; f(&v);' 'fn f(mut r: &Vec<i64>) { for x in r.iter_mut() { *x += 10; } }'
refused "a part assigned in a match on &mut of a shared reference" CL3008 'let o = Some(4); let mut r = &o; match &mut r { Some(x) => { *x += 5; }, None => {} }'
refused "a part cleared in a match on &mut of a shared reference" CL3008 "$some"' let mut r: &Option<Vec<i64>> = &o; match &mut r { Some(v) => { v.clear(); '"$grow"' }, None => {} }'
refused "a method that changes a part, in such a match" CL3008 'let o = Some(L { n: 1, v: vec![1] }); let mut r = &o; match &mut r { Some(l) => { l.add(); }, None => {} }'
refused "the whole program of the review" 'CL3008\|CL4005' "$some"' let mut r: &Option<Vec<i64>> = &o; let e: &i64 = match &o { Some(v) => &v[0], None => panic!("none") }; match &mut r { Some(v) => { v.clear(); '"$grow"' }, None => {} } println!("{}", *e);'
# A reference into a copy.
refused "an element of what a match bound" CL4005 "$some"' let e = match &o { Some(v) => &v[0], None => panic!("none") }; println!("{}", *e);'
refused "the same with its type written" CL4005 "$some"' let e: &i64 = match &o { Some(v) => &v[0], None => panic!("none") }; println!("{}", *e);'
refused "a field of what a match bound, returned" CL4005 'let o = Some(S { a: String::from("x"), v: vec![1] }); println!("{}", f(&o));' 'fn f(o: &Option<S>) -> &String { match o { Some(s) => &s.a, None => panic!("none") } }'
refused "an element of what a loop bound" CL4005 'let v = vec![vec![1, 2], vec![3, 4]]; let mut r = &v[0][0]; for x in &v { r = &x[1]; } println!("{}", *r);'
refused "the same over iter()" CL4005 'let v = vec![vec![1, 2], vec![3, 4]]; let mut r = &v[0][0]; for x in v.iter() { r = &x[1]; } println!("{}", *r);'
refused "an element of the whole that a match bound" CL4005 'let t = S { a: String::from("x"), v: vec![1] }; let z = 1; let mut r: &i64 = &z; match &t { x => { r = &x.v[0]; } } println!("{}", *r);'
refused "a part of a tuple bound by let" CL4005 'let t = (String::from("x"), vec![1]); let z = 1; let mut r: &i64 = &z; { let (a, b) = &t; r = &b[0]; println!("{}", a); } println!("{}", *r);'
# The address of a copy, taken where a `&` is expected and none is written.
one='let v = vec![S { a: String::from("x"), v: vec![1] }];'
opt='let o = Some(S { a: String::from("x"), v: vec![1] });'
name='fn name(s: &S) -> &String { &s.a }'
refused "a copy passed to a function that returns a part of it" CL4005 "$opt"' let q = match &o { Some(x) => name(x), None => panic!("n") }; println!("{}", q);' "$name"
refused "the same from a loop, returned" CL4005 "$one"' println!("{}", f(&v));' "$name"' fn f(v: &Vec<S>) -> &String { for x in v { return name(x); } panic!("n") }'
refused "a copy assigned to a reference" CL4005 "$one"' let mut q: &S = &v[0]; for x in &v { q = x; } println!("{}", q.a);'
refused "a copy given to a typed reference" CL4005 "$one"' let mut q = &v[0]; for x in &v { let y: &S = x; q = y; } println!("{}", q.a);'
refused "a copy pushed to a vector of references" 'CL400[45]' "$one"' let mut q: Vec<&S> = vec![]; for x in &v { q.push(x); } println!("{}", q[0].a);'
refused "a copy returned as a reference" CL4005 "$one"' println!("{}", f(&v).a);' 'fn f(v: &Vec<S>) -> &S { for x in v { if x.v[0] == 1 { return x; } } panic!("n") }'
refused "a copy as the value of a function" CL4005 "$opt"' println!("{}", f(&o).a);' 'fn f(o: &Option<S>) -> &S { match o { Some(x) => x, None => panic!("n") } }'
refused "a copy in an Option of a reference" CL4005 "$opt"' println!("{}", f(&o).unwrap().a);' 'fn f(o: &Option<S>) -> Option<&S> { match o { Some(x) => Some(x), None => None } }'
refused "a copy in a struct with a reference" CL4005 "$opt"' println!("{}", f(&o).s.a);' 'struct H { s: &S } fn f(o: &Option<S>) -> H { match o { Some(x) => H { s: x }, None => panic!("n") } }'
# Joined paths (a function with many branches) once lost what still referred to a variable that only some of them set.
refused "an element kept from a loop after many branches" CL4005 'let z = 7; let w = vec![vec![1, 2]]; let v = vec![S { a: String::from("a"), v: vec![3] }]; let t = (1, 5); let mut r: &i64 = &z; match &w[0] { a => { for b in w.iter() { } match &t { (c, _) => { for d in w.iter() { } } } } } for x in v.iter() { r = &x.v[0]; match &w[0] { e => { } } } println!("{}", *r);'
# A change through one of two shared references, where the type of the vector was not written.
refused "a push through a shared reference while an element is lent" CL3008 "$some"' let x = o.unwrap(); let a = &x; let b = &x; let q = &a[0]; for i in 0..100 { b.push(i); } println!("{}", *q);'
refused "the same for a value out of a map" CL3008 'let mut m: Map<String, Vec<i64>> = Map::new(); m.insert("a", vec![1]); let x = m.get("a").unwrap(); let a = &x; let b = &x; let q = &a[0]; b.push(3); println!("{}", *q);'
refused "a push through a &Vec parameter" CL3008 'let v = vec![1]; f(&v);' 'fn f(v: &Vec<i64>) { v.push(1); }'
# What stays allowed.
prints "references read out of a copy" '6 6' 'let a = 5; let b = 6; let v = vec![&a, &b]; let mut r = &a; for x in &v { r = *x; } println!("{}", *r); let o = Some(&b); let q = match &o { Some(x) => *x, None => &a }; println!("{}", *q);'
prints "references used inside the arm and the loop" 'x 1 y 3 2' 'let v = vec![S { a: String::from("x"), v: vec![1, 2] }, S { a: String::from("y"), v: vec![3] }]; for s in &v { let q = &s.v; println!("{} {}", s.a, q[0]); } match &v[0] { s => { let w = &s.v; println!("{}", w.len()); } }' 
prints "a copy used more than once" 'x x x 1 x 1' "$one"' for s in &v { show(s); show(s); let y = s; let z = y; show(z); println!("{}", count(y) + count(z) - 1); } match &v[0] { s => { show(s); println!("{}", count(s)); } }' 'fn show(s: &S) { println!("{}", s.a); } fn count(s: &S) -> i64 { s.v[0] }'
prints "a match on &mut of a shared reference that only reads" '4' 'let o = Some(4); let mut r = &o; match &mut r { Some(x) => { println!("{}", x); }, None => {} }'
prints "a Json changed through a & of it" '3 {"k":1,"z":9}' 'let j = std::json::parse("{\"a\":[1,2],\"o\":{\"k\":1}}").unwrap(); let a = &j.get("a").unwrap(); a.push(std::json::parse("3").unwrap()); let o = &j.get("o").unwrap(); o.set("z", std::json::parse("9").unwrap()); println!("{} {}", a.len(), o.stringify());'
prints "a key of a Json and of a Map that ends before them" '2 b' 'let mut j = std::json::parse("{}").unwrap().clone(); let mut m: Map<String, String> = Map::new(); for n in vec!["a", "b"] { let key: String = n.clone(); let state = j; state.set(&key, std::json::parse("1").unwrap()); j = state; m.insert(&key, key.clone()); } println!("{} {}", j.len(), m.get("b").unwrap());'
