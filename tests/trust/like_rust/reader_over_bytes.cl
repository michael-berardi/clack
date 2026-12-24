struct F<'a> { b: &'a [u8], at: usize }
impl<'a> F<'a> { fn new(s: &'a str) -> Self { Self { b: s.as_bytes(), at: 0 } } fn next(&mut self) -> Option<u8> { let c = self.b.get(self.at).copied(); self.at += 1; c } fn rest(&self) -> &'a [u8] { &self.b[self.at..] } }
fn main() { let s = "xyz".to_string(); let mut f = F::new(&s); f.next(); println!("{:?}", f.rest()); }
