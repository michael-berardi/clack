// CL4004
use std::ops::{Index, IndexMut};
struct G { v: Vec<String> }
impl Index<usize> for G { type Output = String; fn index(&self, i: usize) -> &String { &self.v[i] } }
impl IndexMut<usize> for G { fn index_mut(&mut self, i: usize) -> &mut String { &mut self.v[i] } }
fn main() { let mut g = G { v: vec!["a".to_string()] }; let r = &g[0]; g[0] = "b".to_string(); println!("{}", r); }
