// CL4005
use std::cell::RefCell;
fn f(v: &Vec<i32>) -> &Vec<i32> { v }
fn main() { let c = RefCell::new(vec![1, 2, 3]); let r = f(&c.borrow()); println!("{:?}", r); }
