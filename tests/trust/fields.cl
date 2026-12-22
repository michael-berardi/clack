// Two fields of one thing are two places: each can be lent, read and changed while the other is lent.
struct I { p: i64, q: i64 }
struct S { n: i64, k: i64, v: Vec<i64>, i: I }
struct M { a: &mut i64, b: &mut i64 }
struct R { a: &i64, b: &i64 }
fn two(a: &mut i64, b: &mut i64) { *a += 1; *b += 2; }
fn add(a: &mut i64, b: &i64) { *a += *b; }
fn put(v: &mut Vec<i64>, b: &i64) { v.push(*b); }
fn swapped(r: &mut R) { let t = r.a; r.a = r.b; r.b = t; }
fn total(v: &Vec<i64>) -> i64 { let mut t = 0; for e in v.iter() { t += *e; } t }
fn context(m: &mut M) { two(m.a, m.b); two(&mut *m.b, &mut *m.a); }
fn taken(m: M) { two(m.a, m.b); }
impl I { fn first(&mut self) -> &mut i64 { &mut self.p } fn second(&self) -> &i64 { &self.q } }
impl S {
    fn both(&mut self) { two(&mut self.n, &mut self.k); add(&mut self.n, &self.k); put(&mut self.v, &self.n); }
    fn sums(&mut self) { for e in &mut self.v { *e += self.k; self.n += *e; } for e in self.v.iter() { self.k += *e; } }
    fn list(&mut self) -> &mut Vec<i64> { &mut self.v }
    fn deep(&mut self) -> &mut i64 { self.i.first() }
}
struct H { s: &mut S, c: i64 }
impl H { fn all(&mut self) { two(&mut self.c, &mut self.s.k); two(&mut self.s.n, &mut self.c); self.s.v.push(self.c); let v = &mut self.s.v; v.push(self.c); } }
fn number(h: H) -> &mut i64 { &mut h.s.n }
fn list_of(h: &mut H) -> &mut Vec<i64> { &mut h.s.v }
fn give(o: Option<&mut i64>, v: &i64) { match o { Some(x) => add(x, v), None => {} } }
fn show(what: &str, s: &S) { println!("{}: {} {} {} {} {}", what, s.n, s.k, total(&s.v), s.i.p, s.i.q); }
fn main() {
    let mut s = S { n: 1, k: 2, v: vec![10, 20], i: I { p: 5, q: 6 } };
    two(&mut s.n, &mut s.k); show("two fields", &s);
    s.both(); show("two fields of self", &s);
    s.sums(); show("a loop over one, a change of the other", &s);
    let a = &mut s.n; let b = &mut s.i.p; *a += s.k; *b += 1; *a += 1; show("read beside a &mut", &s);
    let r = &mut s; let v = &mut r.v; v.push(r.n); v.push(r.i.q); show("through a &mut", &s);
    s.list().push(1); let l = s.list(); l.push(2); show("a method's &mut", &s);
    let p = s.i.first(); s.n = 100; *p = 7; show("a method of a field, beside another field", &s);
    let q = s.i.second(); s.k = *q; println!("{}", *q);
    *s.deep() += 1; (*s.deep()) += 1; show("a field's method returned on", &s);
    let mut x = 1; let mut y = 2;
    let t = (&mut x, &mut y); two(t.0, t.1); two(t.1, t.0); println!("{} {}", x, y);
    let t = (&mut x, &mut y); let (a, b) = t; two(a, b); println!("{} {}", x, y);
    let mut m = M { a: &mut x, b: &mut y }; two(m.a, m.b); context(&mut m); taken(m); println!("{} {}", x, y);
    let mut e = (1, 2); two(&mut e.0, &mut e.1); println!("{} {}", e.0, e.1);
    let mut g = R { a: &x, b: &y }; swapped(&mut g); println!("{} {}", *g.a, *g.b);
    let mut c = vec![vec![1, 2], vec![3]]; let mut n = 0; for e in c[0].iter() { n += *e + c[1][0]; } c.push(vec![n]); println!("{} {}", c.len(), c[2][0]);
    // A struct that holds a `&mut` to another one: its own fields, and those behind it.
    let mut h = H { s: &mut s, c: 0 };
    h.s.n = 5; h.s.v.push(h.s.n); list_of(&mut h).push(9); two(&mut h.c, &mut h.s.k); h.all();
    let r = &mut h; r.s.n = r.c; r.s.v.push(r.s.n);
    let q = number(h); *q += 1; show("behind a field", &s);
    let mut w = 1; give(Some(&mut w), &s.n); give(None, &s.k); println!("{}", w);
    // A match on `&mut` of anything changes the thing itself, and gives a reference like any other.
    let mut i = 10; match &mut i { 0 => {}, j => { *j += 1; } }
    let mut t = String::from("hi"); match &mut t { u => { u.push_str("!"); } }
    let mut l = vec![1, 2]; match &mut l { m => { m.push(3); } }
    println!("{} {} {}", i, t, l.len());
    let mut o = Some(String::from("some")); let mut f = String::from("none");
    let r = match &mut o { Some(s) => s, None => &mut f }; r.push_str("thing"); println!("{}", r);
    let mut z = 0; for x in &mut l { let r = if *x > 1 { x } else { &mut z }; *r += 10; } println!("{} {} {} {}", z, l[0], l[1], l[2]);
}
