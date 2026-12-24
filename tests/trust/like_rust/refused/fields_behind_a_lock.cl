// CL4004
use std::sync::Mutex;
#[derive(Debug)] struct O { a: Vec<i64> }
struct S<'a> { x: Option<&'a O>, y: Vec<&'a O> }
fn main() { let o = O { a: vec![1] }; let r; let q; { let m = Mutex::new(S { x: None, y: vec![] }); { let mut g = m.lock().unwrap(); g.x = Some(&o); g.y.push(&o); } r = m.lock().unwrap().x; q = m.lock().unwrap().y.pop(); } drop(o); println!("{:?} {:?}", r, q); }
