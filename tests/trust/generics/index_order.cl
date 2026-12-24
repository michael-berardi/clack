use std::ops::{Index, IndexMut};
struct G { d: Vec<String>, n: Vec<i64> }
impl Index<usize> for G { type Output = i64; fn index(&self, p: usize) -> &i64 { println!("i{}", p); &self.n[p] } }
impl IndexMut<usize> for G { fn index_mut(&mut self, p: usize) -> &mut i64 { println!("m{}", p); &mut self.n[p] } }
fn at(n: usize) -> usize { println!("at{}", n); n }
fn main() { let mut g = G { d: vec![], n: vec![1, 2, 3] }; g[at(0)] = g[at(1)] + 1; g[at(2)] += g[at(0)]; g[1] = 5; g.d.push("s".to_string()); println!("{:?} {:?}", g.n, g.d); }
