// A Box or an Arc is shown as what it has, also one of a dyn; test_like_rust.sh looks that nothing of it stays behind.
use std::error::Error;
fn bad() -> Result<i64, Box<dyn Error>> { let n: i64 = "x".parse()?; Ok(n) }
#[derive(Debug)] struct E1(i64);
impl std::fmt::Display for E1 { fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { write!(f, "e{}", self.0) } }
impl Error for E1 {}
fn main() {
    if let Err(e) = bad() { println!("a {e}"); }
    let b: Box<dyn Error> = Box::new(E1(3)); println!("b {b}"); println!("{}", b.to_string());
    let c: Box<E1> = Box::new(E1(4)); println!("c {c}"); println!("{}", c.to_string());
    let s: Box<String> = Box::new("s".to_string()); println!("d {s} {}", s.to_string());
    let a = std::sync::Arc::new(E1(5)); println!("e {a} {:?}", a);
}
