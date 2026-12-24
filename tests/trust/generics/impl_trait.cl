use std::fmt::{Debug, Display};
fn a(n: i64) -> impl Display { if n > 1 { return format!("many"); } "one".to_string() }
fn b<T: Debug + Clone>(t: T) -> impl Debug { vec![t.clone(), t] }
trait Shape { fn area(&self) -> i64; } struct Sq(i64); impl Shape for Sq { fn area(&self) -> i64 { self.0 * self.0 } }
struct Fac { n: i64 }
impl Fac { fn make(&self) -> impl Shape { Sq(self.n) } fn new() -> Self { Fac { n: later() } } }
fn later() -> i64 { let s = Fac { n: 3 }.make(); s.area() }
fn chain() -> impl Shape { Fac { n: 5 }.make() }
struct Bell(String); impl Drop for Bell { fn drop(&mut self) { println!("ding {}", self.0); } }
fn guard(p: &str) -> impl Drop { Bell(p.to_string()) }
fn main() { let _g = guard("x"); println!("{} {}", a(1), a(2)); println!("{:?} {:?}", b(3), b("q")); println!("{} {}", Fac::new().n, chain().area()); let s: Box<dyn Shape> = Box::new(chain()); println!("{}", s.area()); }
