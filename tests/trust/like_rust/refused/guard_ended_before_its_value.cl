// CL4005
use std::cell::RefCell;
fn main() { let c = RefCell::new(vec![1, 2, 3]); let r = c.borrow().first().unwrap(); println!("{}", r); }
