// A part that is taken out of a variable with `unwrap` ends where Rust ends it, and once
struct A { s: String }
impl A { fn n(&self) -> usize { self.s.len() } }
impl Drop for A { fn drop(&mut self) { println!("drop {}", self.s); } }
struct P<T> { v: T }
fn a(s: &str) -> A { A { s: s.to_string() } }
fn q0() { let l = Some(a("p")); println!("{}", l.unwrap().n()); println!("end"); }
fn q1() { let l = Some(a("p")); { let x = l.unwrap(); println!("in"); } println!("end"); }
fn q2() { let l = (Some(a("p")), a("q")); println!("{}", l.0.unwrap().n()); println!("end"); }
fn q3() { let x = a("p"); let l = [x, a("q")]; println!("end {}", l.len()); }
fn q4() { let x = a("p"); let l = (x, a("q")); println!("end {}", l.1.n()); }
fn q5() { let x = a("p"); let l = Some(x); println!("end {}", l.is_some()); }
fn q6() { for i in 0..2 { let x = Some(a("p")); if i == 0 { x.unwrap(); println!("t"); } else { println!("u"); } } println!("end"); }
fn r0() { let l = P { v: Some(a("x")) }; println!("{}", l.v.unwrap().n()); }
fn r1() { let l = P { v: P { v: Some(a("x")) } }; println!("{}", l.v.v.unwrap().n()); }
fn r2() { let l = P { v: Some(a("x")) }; let x = l.v.unwrap(); println!("{}", x.n()); }
fn r3() { let l = (Some(a("x")), 1); let x = l.0.unwrap(); println!("{} {}", x.n(), l.1); }
fn r4() { let l = (Some(a("x")), Some(a("yy"))); println!("{}", l.0.unwrap().n()); println!("{}", l.1.unwrap().n()); }
fn main() { q0(); q1(); q2(); q3(); q4(); q5(); q6(); r0(); r1(); r2(); r3(); r4(); }
