// CL4005
use std::cell::RefCell; fn main() { let g; { let c = RefCell::new(vec![1]); g = c.borrow(); } println!("{:?}", *g); }
