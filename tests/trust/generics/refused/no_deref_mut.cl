// CL3008
use std::ops::Deref;
struct P { n: i64 }
struct G { p: P }
impl Deref for G { type Target = P; fn deref(&self) -> &P { &self.p } }
fn main() { let mut g = G { p: P { n: 1 } }; g.n = 2; println!("{}", g.n); }
