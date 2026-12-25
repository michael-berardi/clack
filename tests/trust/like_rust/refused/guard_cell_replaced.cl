// CL4004
use std::cell::RefCell; fn main() { let mut c = RefCell::new(vec![1]); let g = c.borrow(); c = RefCell::new(vec![2]); println!("{:?}", *g); }
