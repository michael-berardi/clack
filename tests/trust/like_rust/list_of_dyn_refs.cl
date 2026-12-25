trait B { fn n(&self) -> usize; }
impl B for String { fn n(&self) -> usize { self.len() } }
impl B for i32 { fn n(&self) -> usize { 1 } }
fn all(x: &[&dyn B]) -> usize { x.iter().map(|b| b.n()).sum() }
fn main() { let s = "abc".to_string(); println!("{}", all(&[&s, &5i32, &"four".to_string()])); }
