// CL4004
use std::cell::RefCell;
#[derive(Debug)] struct O { a: Vec<i64> }
fn main() { let r; let o = O { a: vec![1] }; { let m = RefCell::new(vec![&o]); r = m.borrow_mut().pop(); } drop(o); println!("{:?}", r); }
