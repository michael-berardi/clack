#!/usr/bin/env bash
# Values without a name: what a method returns or stores may refer to its receiver, and a `&` may be made of a library's result. Such a
# reference ends with the block. Also numbers and assignments whose type is only found on the way. 0.5.1 compiled the refused programs:
# they read freed memory, stored a cut-off number, or failed in the C compiler.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-unnamed.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
refused() {  # code, what; the program on stdin
  cat > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $2: accepted"; bad=1
  elif grep -q "$1" "$tmp/log"; then echo "ok   $2"; else echo "FAIL $2: $(head -1 "$tmp/log")"; bad=1; fi
}
not_built() {  # code, what; the program on stdin
  cat > "$tmp/p.cl"
  if "$clack" build -o "$tmp/p" "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $2: built"; bad=1
  elif grep -q "$1" "$tmp/log"; then echo "ok   $2"; else echo "FAIL $2: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # output, what; the program on stdin
  cat > "$tmp/p.cl"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$1 " ]; then echo "ok   $2"; else echo "FAIL $2: expected [$1], got [${got:0:300}]"; bad=1; fi
}
refused CL4005 "a method that stores a reference to its nameless receiver" <<'E'
struct B { x: i64 }
impl B { fn store(&self, dst: &mut Vec<&i64>) { dst.push(&self.x); } }
fn make() -> B { B { x: 42 } }
fn fill(dst: &mut Vec<&i64>) { make().store(dst); }
fn main() { let mut dst: Vec<&i64> = vec![]; fill(&mut dst); println!("{}", *dst[0]); }
E
refused CL4005 "the same with &mut self, in a block" <<'E'
struct B { x: i64 }
impl B { fn store(&mut self, dst: &mut Vec<&i64>) { self.x = 7; dst.push(&self.x); } }
fn make() -> B { B { x: 42 } }
fn main() { let mut dst: Vec<&i64> = vec![]; { make().store(&mut dst); } println!("{}", *dst[0]); }
E
refused CL4005 "the receiver is what an Option held" <<'E'
struct B { x: i64 }
impl B { fn store(&self, dst: &mut Vec<&i64>) { dst.push(&self.x); } }
fn fill(o: Option<B>, dst: &mut Vec<&i64>) { o.unwrap().store(dst); }
fn main() { let mut dst: Vec<&i64> = vec![]; fill(Some(B { x: 3 }), &mut dst); println!("{}", *dst[0]); }
E
refused CL4005 "iter of a nameless list, stored" <<'E'
fn make() -> Vec<i64> { vec![1, 2, 3] }
fn fill(dst: &mut Vec<&Vec<i64>>) { dst.push(make().iter()); }
fn main() { let mut dst: Vec<&Vec<i64>> = vec![]; fill(&mut dst); println!("{}", dst[0].len()); }
E
refused CL4005 "iter of a nameless list, kept after its block" <<'E'
fn make() -> Vec<i64> { vec![1, 2, 3] }
fn main() { let mut n = 0; let e: Vec<i64> = vec![]; let mut it = &e; { it = make().iter(); } for x in it { n += x; } println!("{}", n); }
E
refused CL4005 "first of a nameless list with a &mut in it" <<'E'
fn make(v: &mut Vec<i64>) -> Vec<(&mut Vec<i64>, i64)> { vec![(v, 1)] }
fn main() { let mut v: Vec<i64> = vec![1]; let mut w: Vec<i64> = vec![2]; let mut keep: Vec<(&mut Vec<i64>, i64)> = vec![(&mut w, 2)]; let mut r = keep.first(); { r = make(&mut v).first(); } println!("{}", r.unwrap().1); }
E
not_built CL6001 "as_bytes where a & is wanted" <<'E'
fn fill(s: &String, l: &mut Vec<&Vec<u8>>) { l.push(s.as_bytes()); }
fn main() { let s = String::from("hello"); let mut l: Vec<&Vec<u8>> = vec![]; fill(&s, &mut l); println!("{}", l[0].len()); }
E
prints "hello, hello, hello 23" "trim: a list of texts keeps its own" <<'E'
fn fill(s: &String, l: &mut Vec<&String>) { l.push(s.trim()); }
fn main() { let s = String::from(" hello, hello, hello "); let mut l: Vec<&String> = vec![]; fill(&s, &mut l); let z = String::from("another text of its own"); println!("{} {}", l[0], z.len()); }
E
prints "HELLO, HELLO, HELLO 23" "to_uppercase: a list of texts keeps its own" <<'E'
fn fill(s: &String, l: &mut Vec<&String>) { l.push(s.to_uppercase()); }
fn main() { let s = String::from("hello, hello, hello"); let mut l: Vec<&String> = vec![]; fill(&s, &mut l); let z = String::from("another text of its own"); println!("{} {}", l[0], z.len()); }
E
refused CL4005 "split" <<'E'
fn fill(s: &String, l: &mut Vec<&Vec<String>>) { l.push(s.split(",")); }
fn main() { let s = String::from("a,b"); let mut l: Vec<&Vec<String>> = vec![]; fill(&s, &mut l); println!("{}", l[0].len()); }
E
refused CL4005 "keys of a map" <<'E'
fn fill(m: &Map<String, i64>, l: &mut Vec<&Vec<String>>) { l.push(m.keys()); }
fn main() { let mut m: Map<String, i64> = Map::new(); m.insert("a", 1); let mut l: Vec<&Vec<String>> = vec![]; fill(&m, &mut l); println!("{}", l[0].len()); }
E
refused CL3003 "push on what an Option held" <<'E'
fn main() { let mut v: Vec<u8> = vec![]; let o: Option<&mut Vec<u8>> = Some(&mut v); o.unwrap().push(300); println!("{}", v[0]); }
E
refused CL3003 "the first element says the type" <<'E'
fn main() { let w = vec![1u8, 300]; println!("{}", w[1]); }
E
refused CL3003 "the smallest i64 in a list of u64" <<'E'
fn main() { let u: Vec<u64> = vec![-9223372036854775808]; println!("{}", u[0]); }
E
refused CL3003 "push on what a method lends" <<'E'
struct B { v: Vec<u8> }
impl B { fn vm(&mut self) -> &mut Vec<u8> { &mut self.v } }
fn main() { let mut b = B { v: vec![] }; b.vm().push(300); println!("{}", b.v[0]); }
E
refused CL3003 "unwrap_or of a Result" <<'E'
fn f() -> Result<u8, String> { Err(String::from("no")) }
fn main() { let r = f(); let x = r.unwrap_or(300); println!("{}", x); }
E
refused CL3003 "an i8 in a list of u16" <<'E'
fn main() { let a: i8 = -5; let v: Vec<u16> = vec![a]; println!("{}", v[0]); }
E
refused CL3003 "an i64 in a list of f32" <<'E'
fn main() { let a: i64 = 100000001; let v: Vec<f32> = vec![a]; println!("{}", v[0]); }
E
refused CL3003 "a push after a typed first element" <<'E'
fn main() { let mut w = vec![1u8]; w.push(300); println!("{}", w[1]); }
E
refused CL3003 "f64 arithmetic in a list of f32" <<'E'
fn main() { let a: f64 = 1.1; let v: Vec<f32> = vec![a * 2.0]; println!("{}", v[0]); }
E
refused CL3003 "another struct through a &mut of no written type" <<'E'
struct A { x: i64 }
struct B { y: i64 }
fn main() { let mut a = A { x: 1 }; let o: Option<&mut A> = Some(&mut a); let r = o.unwrap(); *r = B { y: 2 }; println!("{}", a.x); }
E
refused CL3003 "a number for a list" <<'E'
fn main() { let mut a: Vec<i64> = vec![1]; let o: Option<&mut Vec<i64>> = Some(&mut a); let r = o.unwrap(); *r = 42; println!("{}", a.len()); }
E
refused CL3003 "a String for a struct" <<'E'
struct A { x: i64 }
fn main() { let mut a = A { x: 1 }; let o: Option<&mut A> = Some(&mut a); let r = o.unwrap(); *r = String::from("x"); println!("{}", a.x); }
E
refused CL3003 "an Option for a struct" <<'E'
struct A { x: i64 }
fn main() { let mut a = A { x: 1 }; let o: Option<&mut A> = Some(&mut a); let r = o.unwrap(); *r = Some(3); println!("{}", a.x); }
E
prints "42 3 1 6 HELLO 2" "methods on values without a name" <<'E'
struct B { x: i64 }
impl B { fn store(&self, dst: &mut Vec<i64>) { dst.push(self.x); } fn get(&self) -> &i64 { &self.x } }
fn make() -> B { B { x: 42 } }
fn list() -> Vec<i64> { vec![1, 2, 3] }
fn main() { let mut d: Vec<i64> = vec![]; make().store(&mut d); let n = list().len(); let f = list().first().unwrap(); let mut t = 0; for x in list().iter() { t += x; } let s = String::from(" hello "); let u = s.trim().to_uppercase(); let p = String::from("a,b").split(",").len(); println!("{} {} {} {} {} {}", d[0], n, f, t, u, p); }
E
prints "42 2" "a named receiver may be stored, a trimmed copy may be looked at" <<'E'
struct B { x: i64 }
impl B { fn store(&self, dst: &mut Vec<&i64>) { dst.push(&self.x); } }
fn make() -> B { B { x: 42 } }
fn look(s: &String) -> usize { s.len() }
fn main() { let b = make(); let mut dst: Vec<&i64> = vec![]; b.store(&mut dst); let s = String::from(" hi "); println!("{} {}", *dst[0], look(s.trim())); }
E
prints "-1 3 -1.5 -2.5 0.5" "negative f32 literals and sums of them" <<'E'
fn main() { let a: Vec<f32> = vec![-1.0, 0.0, 1.0]; let b: Vec<f32> = vec![1.0 + 2.0]; let mut v: Vec<f32> = vec![]; v.push(-1.5); let o: Option<f32> = Some(-2.5); let mut m: Map<String, f32> = Map::new(); m.insert("a", 0.5); println!("{} {} {} {} {}", a[0], b[0], v[0], o.unwrap(), m.get("a").unwrap()); }
E
prints "-1.5 -1.5" "a negative f32 literal through a &mut" <<'E'
fn main() { let mut v: Vec<f32> = vec![1.0, 2.0]; for x in &mut v { *x = -1.5; } println!("{} {}", v[0], v[1]); }
E
prints "3 -1.5 4.5" "f32 arithmetic" <<'E'
fn main() { let x: f32 = 1.5; let v: Vec<f32> = vec![x * 2.0, -x, (x + x) * 1.5]; println!("{} {} {}", v[0], v[1], v[2]); }
E
prints "2 1" "if arms in a list of u8" <<'E'
fn main() { let c = false; let v: Vec<u8> = vec![if c { 1 } else { 2 }]; let mut w: Vec<u8> = vec![]; w.push(if c { 2 } else { 1 }); println!("{} {}", v[0], w[0]); }
E
prints "2 1.5" "if and match arms in a list of f32" <<'E'
fn main() { let c = false; let v: Vec<f32> = vec![if c { 1.0 } else { 2.0 }]; let k = 1; let w: Vec<f32> = vec![match k { 1 => 1.5, _ => 0.5 }]; println!("{} {}", v[0], w[0]); }
E
prints "3 200" "match arms, and a literal after a u8" <<'E'
fn main() { let k = 1; let v: Vec<u8> = vec![match k { 1 => 3, _ => 4 }]; let a: u8 = 200; let w = vec![a, 100]; println!("{} {}", v[0], w[0]); }
E
prints "5 2 1" "a struct, a list and an enum through a &mut" <<'E'
struct A { x: i64 }
enum E { P, Q(i64) }
fn main() { let mut a = A { x: 1 }; let mut v: Vec<i64> = vec![]; let mut e = E::P; { let o: Option<&mut A> = Some(&mut a); let r = o.unwrap(); *r = A { x: 5 }; } { let o: Option<&mut Vec<i64>> = Some(&mut v); let r = o.unwrap(); *r = vec![1, 2]; } { let o: Option<&mut E> = Some(&mut e); let r = o.unwrap(); *r = E::Q(1); } let q = match e { E::P => 0, E::Q(n) => n }; println!("{} {} {}", a.x, v.len(), q); }
E
prints "1 9 2" "an alias and an Option through a &mut" <<'E'
type Id = i64;
struct A { x: i64 }
type Al = A;
impl A { fn new(x: i64) -> Self { A { x: x } } }
fn main() { let mut a = A { x: 1 }; { let o: Option<&mut Al> = Some(&mut a); let r = o.unwrap(); *r = A::new(9); } let mut o2: Option<i64> = None; { let p: Option<&mut Option<i64>> = Some(&mut o2); let r = p.unwrap(); *r = Some(2); } let mut n: Id = 0; { let p: Option<&mut Id> = Some(&mut n); let r = p.unwrap(); *r = 1; } println!("{} {} {}", n, a.x, o2.unwrap()); }
E
prints "1 b 3 2 5" "chains on nameless values" <<'E'
struct P { name: String, list: Vec<i64> }
impl P { fn first(&self) -> &i64 { &self.list[0] } fn me(&mut self) -> &mut P { self.list.push(9); self } }
fn p() -> P { P { name: String::from("b"), list: vec![1, 2] } }
fn n() -> String { p().name.clone() }
fn cnt() -> usize { let it = p().list.iter(); it.len() }
fn main() { let a = *p().first(); let b = n(); let c = p().me().list.len(); let d = cnt(); let e = p().list.get(1).unwrap(); println!("{} {} {} {} {}", a, b, c, d, *e + 3); }
E
prints "a-b 3 hello 4" "library results as receivers and arguments" <<'E'
fn mk() -> Option<Vec<String>> { Some(vec![String::from("a"), String::from("b")]) }
fn keep(m: &Map<String, Vec<i64>>) -> i64 { let mut t = 0; for k in m.keys().iter() { t += m.get(k).unwrap().len() as i64; } t }
fn main() { let j = mk().unwrap().join("-"); let mut m: Map<String, Vec<i64>> = Map::new(); m.insert("k", vec![1, 2, 3]); let t = String::from("  hello ").trim().to_lowercase(); let mut v: Vec<String> = vec![]; v.push(String::from(" abcd ").trim()); println!("{} {} {} {}", j, keep(&m), t, v[0].len()); }
E
refused CL4005 "a method that borrows, beside one of that name that consumes" <<'E'
struct A { x: i64 } struct B { x: i64 }
impl A { fn store(&self, dst: &mut Vec<&i64>) { dst.push(&self.x); } }
impl B { fn store(self, dst: &mut Vec<i64>) { dst.push(self.x); } }
fn make() -> A { A { x: 42 } }
fn fill(dst: &mut Vec<&i64>) { make().store(dst); }
fn main() { let mut dst: Vec<&i64> = vec![]; fill(&mut dst); println!("{}", *dst[0]); }
E
refused CL4005 "a reference returned out of a nameless value, beside a method that consumes" <<'E'
struct A { x: i64 } struct B { x: i64 }
impl A { fn get(&self) -> &i64 { &self.x } }
impl B { fn get(self) -> i64 { self.x } }
fn make() -> A { A { x: 42 } }
fn leak() -> &i64 { make().get() }
fn main() { println!("{}", *leak()); }
E
prints "42 43 8 10 42 43 7" "methods of one name, borrowing in one type and consuming in another" <<'E'
struct A { x: i64 } struct B { x: i64 }
impl A { fn get(&self) -> i64 { self.x } fn add(&mut self, n: i64) { self.x += n; } fn eat(&self) -> i64 { self.x } }
impl B { fn get(self) -> i64 { self.x + 1 } fn add(self, n: i64) -> i64 { self.x + n } fn eat(self) -> i64 { self.x } }
fn make() -> A { A { x: 42 } }
fn mb() -> B { B { x: 7 } }
fn main() { let mut a = make(); a.add(1); let b = mb(); let o = Some(make()); let l = vec![mb()]; let mut n = 0; for q in l { n += q.eat(); }
  println!("{} {} {} {} {} {} {}", make().get(), a.get(), mb().get(), b.add(3), o.unwrap().eat(), a.eat(), n); }
E
# What a function of a type makes, `T::new()`, is a value of the type it says.
made='struct B { v: Vec<i64> }
impl B { fn at(&self) -> &i64 { &self.v[0] } fn n(&self) -> usize { self.v.len() } fn clear(&mut self) { self.v = vec![]; }
  fn new() -> B { B { v: vec![1] } } fn me() -> Self { Self::new() } fn maybe() -> Option<Self> { Some(B::new()) } fn tried() -> Result<Self, String> { Ok(B::new()) }
  fn pair() -> (B, i64) { (B::new(), 2) } fn first(b: &B) -> &i64 { &b.v[0] } }
struct L { v: i64 } impl L { fn new() -> Vec<B> { vec![B::new()] } }'
while IFS='|' read -r what let place; do
  refused CL4004 "changed while a reference into it is in use: $what" <<< "$made
fn main() { let mut b = $let; let r = $place.at(); $place.clear(); println!(\"{}\", *r); }"
  refused CL4005 "a reference into it returned: $what" <<< "$made
fn go() -> &i64 { let b = $let; $place.at() }
fn main() { println!(\"{}\", *go()); }"
  prints "1 1 0" "read, then changed: $what" <<< "$made
fn main() { let mut b = $let; let n = $place.n(); let r = *$place.at(); $place.clear(); println!(\"{} {} {}\", n, r, $place.n()); }"
done <<'LIST'
T::new()|B::new()|b
one that returns Self|B::me()|b
one that returns an option of Self|B::maybe().unwrap()|b
one that returns a result of Self|B::tried().unwrap()|b
one that returns a tuple|B::pair()|b.0
one that returns a list|L::new()|b[0]
LIST
refused CL4004 "changed while a reference that a function of its type gave is in use" <<< "$made
fn main() { let mut b = B::new(); let r = B::first(&b); b.clear(); println!(\"{}\", *r); }"
# Neither a function of a module nor one of another type with that name is taken for it.
for beside in 'mod cfg { pub fn new() -> i64 { 3 } pub fn first(b: &i64) -> i64 { 1 } pub fn at() -> i64 { 1 } pub fn store(a: &i64, b: &i64) -> i64 { 1 } }' \
              'struct C { q: i64 } impl C { fn new() -> i64 { 3 } fn first(b: &i64) -> i64 { 1 } fn at(&self) -> i64 { self.q } fn store(&self, b: &i64) -> i64 { 1 } }'; do
  refused CL4004 "changed while a reference into it is in use, beside ${beside%% *} with functions of those names" <<< "$beside
$made
fn main() { let mut b = B::new(); let r = b.at(); b.clear(); println!(\"{}\", *r); }"
  refused CL4004 "the same for a reference that T::f gave, beside ${beside%% *}" <<< "$beside
$made
fn main() { let mut b = B::me(); let r = B::first(&b); b.clear(); println!(\"{}\", *r); }"
  refused CL4005 "kept by a T::f, beside ${beside%% *}" <<< "$beside
struct H { d: Vec<&Vec<i64>> } impl H { fn store(h: &mut H, v: &Vec<i64>) { h.d.push(v); } }
fn main() { let mut h = H { d: vec![] }; { let v = vec![1]; H::store(&mut h, &v); } println!(\"{}\", h.d[0][0]); }"
done
# `Vec::new()` is the library's, whatever the program calls its own functions, and so is what goes into the list it makes.
for beside in 'mod cfg { pub fn new() -> i64 { 3 } }' 'fn new() -> i64 { 3 }'; do
  refused CL4004 "changed while a list made by Vec::new() refers to it, beside: $beside" <<< "$beside
fn main() { let mut s = vec![7]; let mut l = Vec::new(); l.push(&s); let r = &l[0][0]; s = vec![]; println!(\"{}\", *r); }"
  refused CL4004 "a &mut put twice into such a list, beside: $beside" <<< "$beside
fn main() { let mut s = vec![7]; let mut l = Vec::new(); l.push(&mut s); l.push(&mut s); println!(\"{}\", l.len()); }"
  refused CL4005 "such a list outlives what it refers to, beside: $beside" <<< "$beside
struct B { v: Vec<i64> }
fn mk() -> Vec<&B> { let b = B { v: vec![7] }; let mut l = Vec::new(); l.push(&b); l }
fn main() { println!(\"{}\", mk()[0].v[0]); }"
done
prints "1 3 4" "Map::new() and Vec::new() beside a new and an open of a module" <<'E'
mod cfg { pub fn new() -> i64 { 3 } pub fn open(k: i64) -> i64 { k } }
fn main() { let mut m = Map::new(); m.insert("a", 1); let mut l = Vec::new(); l.push(cfg::new()); println!("{} {} {}", m.len(), l[0], cfg::open(4)); }
E
refused CL4004 "kept by a function of a type that is called vec" <<'E'
struct H { r: Vec<&Vec<i64>> }
impl H { fn vec(h: &mut H, s: &Vec<i64>) { h.r.push(s); } }
fn main() { let mut s = vec![7]; let mut h = H { r: vec![] }; H::vec(&mut h, &s); s = vec![]; println!("{}", h.r[0][0]); }
E
refused CL4004 "a variant holds a reference, beside a function of the enum with its name" <<'E'
enum Op { Add(&Vec<i64>), Sub }
impl Op { fn Add(k: &Vec<i64>) -> i64 { 1 } }
fn main() { let mut s = vec![7]; let o = Op::Add(&s); s = vec![]; match o { Op::Add(v) => println!("{}", v[0]), Op::Sub => {} } }
E
prints "2 3 4" "functions of the program called new, old and vec" <<'E'
fn new(k: i64) -> i64 { k + 1 }
fn old(k: i64) -> i64 { k + 2 }
fn vec(k: i64) -> i64 { k + 3 }
fn main() { println!("{} {} {}", new(1), old(1), vec(1)); }
E
prints "-29 6 -29" "functions of a type and of a module called old and new" <<'E'
struct T { v: i64 }
impl T { fn old(k: i64) -> i64 { k - 30 } fn new(k: i64) -> i64 { k + 5 } }
mod m { pub fn old(k: i64) -> i64 { k - 30 } }
fn main() { println!("{} {} {}", T::old(1), T::new(1), m::old(1)); }
E
prints "3 4 5" "variants of an enum called old and new, with one value and with two" <<'E'
enum One { old(i64), No }
enum Two { old(i64, i64), new(i64, i64), No }
fn main() {
    let (a, b) = match Two::old(3, 4) { Two::old(a, b) => (a, b), Two::new(a, b) => (b, a), Two::No => (0, 0) };
    let c = match One::old(5) { One::old(c) => c, One::No => 0 };
    println!("{} {} {}", a, b, c);
}
E
prints "3" "a function old without arguments, in a contract" <<'E'
fn old() -> i64 { 3 }
fn f(k: i64) -> i64 requires { k < old() } { k + 1 }
fn main() { println!("{}", f(2)); }
E
prints "8 3" "a function old with two parameters, in a contract beside the contract's old(..)" <<'E'
fn old(k: i64, j: i64) -> i64 { k + j }
fn f(k: i64) -> i64 ensures { result == old(k, 6) } { k + 6 }
fn g(k: &mut i64) ensures { *k == old(*k) + 1 } { *k = *k + 1; }
fn main() { let mut n = 2; let a = f(n); g(&mut n); println!("{} {}", a, n); }
E
refused CL3006 "old(..) of a contract with two values" <<'E'
fn f(k: i64) -> i64 ensures { result == old(k, 9) } { k }
fn main() { println!("{}", f(2)); }
E
prints "1 2 3" "functions of the program called panic, todo and unimplemented" <<'E'
struct T { v: i64 }
impl T { fn panic(&self) -> i64 { 1 } fn todo(k: i64) -> i64 { k } }
fn unimplemented(k: i64) -> i64 { k }
fn main() { let t = T { v: 1 }; println!("{} {} {}", t.panic(), T::todo(2), unimplemented(3)); }
E
# One arm with a reference and another with a value: the value ends with its arm.
for arm in 'ps(4)' '{ let q = ps(7); q }'; do
  cat > "$tmp/p.cl" <<< "struct P { n: i64 }
fn ps(n: i64) -> P { P { n } }
fn main() { let l = vec![ps(1)]; let z = match l.len() { 0 => &l[0], _ => $arm }; println!(\"{}\", z.n); }"
  if "$clack" build -o "$tmp/p" "$tmp/p.cl" > "$tmp/log" 2>&1 || ! grep -q "type mismatch" "$tmp/log"; then echo "FAIL a reference in one arm, and in another: $arm"; bad=1
  else echo "ok   a reference in one arm, and in another: $arm"; fi
done
prints "5 -7 2" "a reference to a literal is of the type that is wanted, and outlives its arm" <<'E'
fn a(x: &u8) -> u8 { *x }
fn b(c: bool) -> &i64 { if c { &1 } else { &2 } }
fn main() { let y: &i32 = &-7; println!("{} {} {}", a(&5), y, b(false)); }
E
refused CL3003 "a literal too large for the reference" <<'E'
fn main() { let y: &u8 = &300; println!("{}", y); }
E
# A method that keeps a reference in a field of what it is called on.
for field in 'd: Vec<&Vec<i64>>|self.d.push(p);|T { d: vec![] }|t.d[0][0]' 'd: Map<String, &Vec<i64>>|self.d.insert("a", p);|T { d: Map::new() }|t.d.get("a").unwrap()[0]' \
             'd: Option<&Vec<i64>>|self.d = Some(p);|T { d: None }|t.d.unwrap()[0]' 'd: Vec<&Vec<i64>>|let me = self; me.d.push(p);|T { d: vec![] }|t.d[0][0]'; do
  IFS='|' read -r has keep make read <<< "$field"
  refused CL4005 "kept by a method: $keep" <<< "struct T { $has }
impl T { fn put(&mut self, p: &Vec<i64>) { $keep } }
fn main() { let mut t = $make; { let s = vec![65]; t.put(&s); } println!(\"{}\", $read); }"
  prints "65" "kept and read: $keep" <<< "struct T { $has }
impl T { fn put(&mut self, p: &Vec<i64>) { $keep } }
fn main() { let s = vec![65]; let mut t = $make; t.put(&s); println!(\"{}\", $read); }"
done
exit $bad
