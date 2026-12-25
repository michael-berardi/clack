// CL4004
use std::cell::RefCell;
#[derive(Debug)] struct O { a: Vec<i64> }
fn main() { let m = RefCell::new(None); let o = O { a: vec![1] }; let r; { let mut g = m.borrow_mut(); *g = Some(&o); r = *g; } drop(o); println!("{:?}", r); }
