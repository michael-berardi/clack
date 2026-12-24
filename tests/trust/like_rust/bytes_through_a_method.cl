struct B { s: String }
impl B { fn bytes(&self) -> &[u8] { self.s.as_bytes() } fn head(&self, n: usize) -> &[u8] { &self.bytes()[1..n + 1] } }
fn main() { let b = B { s: "xyz".to_string() }; println!("{:?} {:?}", b.bytes(), b.head(1)); }
