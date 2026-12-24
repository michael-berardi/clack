//! A `&String` that a function gives out of a match, an if, a loop or a block.
struct A { s: String, t: String }
struct B { s: String, k: i64 }
enum E { X(A), Y(B) }
impl E {
    fn text(&self) -> &String { match self { E::X(a) => &a.s, E::Y(b) => &b.s } }
    fn deep(&self) -> &String { match self { E::X(a) => a.a(), E::Y(b) => { if b.k > 0 { return &b.s; } &b.s } } }
}
impl A {
    fn a(&self) -> &String { if self.s.len() > 3 { &self.s } else { &self.t } }
    fn b(&self) -> &String { match self.s.len() { 0 => &self.t, _ => &self.s } }
    fn c(&self) -> &String { return if self.s.is_empty() { &self.t } else { &self.s }; }
    fn d(&self) -> &String { loop { break if self.t.is_empty() { self.a() } else { self.b() }; } }
    fn e<'a>(&'a self, all: &'a [String]) -> &'a String { let mut best = &self.t; for s in all { if s.len() > best.len() { best = s; } } best }
    fn f<'a>(&'a self, all: &'a [String]) -> &'a String { let found = if all.is_empty() { &self.s } else { &all[0] }; unsafe { found } }
    fn g(&self) -> Option<&String> { if self.s.is_empty() { None } else { Some(match self.t.len() { 1 => &self.t, _ => &self.s }) } }
}
fn main() {
    let x = A { s: "abcd".to_string(), t: "t".to_string() };
    let all = vec!["one".to_string(), "three".to_string()];
    println!("{} {} {} {} {} {} {:?}", x.a(), x.b(), x.c(), x.d(), x.e(&all), x.f(&all), x.g());
    println!("{} {} {}", x.e(&[]), x.f(&[]), x.a().len());
    let kept = { let f = |a: &A| a.b().len(); f(&x) };
    let e = E::X(x);
    let y = E::Y(B { s: "bb".to_string(), k: 1 });
    println!("{} {} {} {} {}", e.text(), e.deep(), y.text(), y.deep(), kept);
    let c = y.text().clone();
    drop(y);
    println!("{}", c);
}
