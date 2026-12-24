// CL4004
use std::collections::HashMap;
#[derive(Debug)] struct O { a: Vec<i64> }
fn f<'a>(m: &mut HashMap<i64, &'a O>, x: &'a O) -> &'a O { *m.entry(1).or_insert(x) }
fn main() { let r; let o = O { a: vec![1] }; { let mut m = HashMap::new(); r = f(&mut m, &o); } drop(o); println!("{:?}", r); }
