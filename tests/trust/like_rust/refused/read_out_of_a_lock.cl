// CL4004
use std::sync::RwLock;
#[derive(Debug)] struct O { a: Vec<i64> }
fn f<'a>(m: &RwLock<Vec<&'a O>>, i: usize) -> &'a O { m.read().unwrap()[i] }
fn h<'a>(m: &RwLock<Vec<&'a O>>) -> Option<&'a O> { let g = m.read().unwrap(); let n = g.iter().find(|x| x.a.len() > 0); n.copied() }
fn main() { let o = O { a: vec![1] }; let r; let q; { let m = RwLock::new(vec![]); m.write().unwrap().push(&o); r = f(&m, 0); q = h(&m); } drop(o); println!("{:?} {:?}", r, q); }
