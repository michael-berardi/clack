// CL4005
use std::cell::RefCell;
#[derive(Debug)] struct S<'a> { a: &'a Vec<i64>, b: Vec<i64> }
fn main() { let o = vec![1i64]; let r; { let m = RefCell::new(S { a: &o, b: vec![] }); r = m.borrow().a; } println!("{:?}", r); let t; { let m = RefCell::new(S { a: &o, b: vec![2] }); let g = m.borrow(); t = &g.b; } println!("{:?}", t); }
