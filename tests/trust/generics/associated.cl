use std::fmt;
trait Shape { const SIDES: i64; type Unit; fn area(&self) -> f64; fn name(&self) -> String { format!("shape{}", Self::SIDES) } fn unit(&self) -> Self::Unit; }
struct Sq { s: f64 }
struct Ci { r: f64 }
impl Shape for Sq { const SIDES: i64 = 4; type Unit = i64; fn area(&self) -> f64 { self.s * self.s } fn unit(&self) -> i64 { 7 } }
impl Shape for Ci { const SIDES: i64 = 0; type Unit = String; fn area(&self) -> f64 { 3.0 * self.r } fn name(&self) -> String { "circle".to_string() } fn unit(&self) -> String { "u".to_string() } }
fn show<S: Shape>(s: &S) -> String where S::Unit: fmt::Display { format!("{} {} {}", s.name(), s.area(), s.unit()) }
impl fmt::Display for Sq { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { write!(f, "Sq({})", self.s) } }
#[derive(Default, Debug)]
struct Conf { n: i64, s: String, v: Vec<i64>, o: Option<i64> }
struct Id(i64);
impl From<i64> for Id { fn from(n: i64) -> Self { Id(n) } }
fn apply(f: impl Fn(i64) -> i64, n: i64) -> i64 { f(n) }
fn twice(n: i64) -> i64 { n * 2 }
fn map_all<A, B, F: Fn(A) -> B>(v: Vec<A>, f: F) -> Vec<B> { let mut o = Vec::new(); for x in v { o.push(f(x)); } o }
fn text(n: i64) -> String { format!("<{}>", n) }
fn main() {
    println!("{} | {}", show(&Sq { s: 2.0 }), show(&Ci { r: 1.0 }));
    println!("{}", Sq { s: 1.5 }); let s = Sq { s: 2.5 }.to_string(); println!("{}", s);
    println!("{:?}", Conf::default());
    let c = Conf { n: 3, ..Default::default() }; println!("{}", c.n);
    let i: Id = 5.into(); println!("{} {}", i.0, Id::from(6).0);
    println!("{} {:?}", apply(twice, 4), map_all(vec![1, 2], text));
}
