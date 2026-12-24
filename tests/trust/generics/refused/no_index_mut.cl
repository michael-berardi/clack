// CL3008
use std::ops::Index;
struct G { v: Vec<i64> }
impl Index<usize> for G { type Output = i64; fn index(&self, i: usize) -> &i64 { &self.v[i] } }
fn main() { let mut g = G { v: vec![1] }; g[0] = 2; println!("{}", g[0]); }
