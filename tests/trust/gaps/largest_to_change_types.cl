// The same with types of the program and type parameters, which go another way through the compiler
#[derive(Debug, PartialEq, Eq, PartialOrd, Ord, Clone)] struct P { n: i32, s: String } fn ps() -> Vec<P> { vec![P { n: 2, s: "x".into() }, P { n: 1, s: "y".into() }] } #[derive(Debug)] struct G<T> { v: Vec<T> } impl<T: Ord> G<T> { fn top(&mut self) -> Option<&mut T> { self.v.iter_mut().max() } fn low(&mut self) -> Option<&mut T> { self.v.iter_mut().min_by(|a, b| a.cmp(b)) } }
fn p0() { let mut v = ps(); if let Some(p) = v.iter_mut().max() { p.s.push('!'); } println!("{:?}", v); }
fn p1() { let mut v = ps(); if let Some(p) = v.iter_mut().min_by(|a, b| a.n.cmp(&b.n)) { p.s.push('!'); } println!("{:?}", v); }
fn p2() { let mut v = ps(); if let Some(p) = v.iter_mut().filter(|p| p.n > 0).max_by_key(|p| p.n) { p.s = "new".into(); } println!("{:?}", v); }
fn p3() { let mut v = ps(); let p = v.iter_mut().reduce(|a, b| if a.n < b.n { a } else { b }).unwrap(); p.n = 50; println!("{:?}", v); }
fn p4() { let mut g = G { v: ps() }; g.top().unwrap().n = 9; g.low().unwrap().n = 8; println!("{:?}", g); }
fn p5() { let mut g = G { v: vec![1, 5, 3] }; *g.top().unwrap() = 0; *g.low().unwrap() = 6; println!("{:?}", g); }
fn p6() { let v = ps(); println!("{:?} {:?}", v[1..].iter().max(), v[..].iter().min()); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); }
