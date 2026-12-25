// CL4005
use std::cell::RefCell;
#[derive(Debug)] struct O { a: Vec<i64> }
fn main() { let m = RefCell::new(None); let r; { let o = O { a: vec![1] }; *m.borrow_mut() = Some(&o); r = *m.borrow(); } println!("{:?}", r); }
