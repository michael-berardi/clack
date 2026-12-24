// CL4004
use std::cell::RefCell; fn main() { let c = RefCell::new(vec![1]); let g = c.borrow_mut(); drop(c); println!("{:?}", *g); }
