// CL4005
use std::cell::RefCell; fn main() { let c = RefCell::new(vec![1, 2]); let x = c.borrow().first(); println!("{:?}", x); }
