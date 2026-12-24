// CL4005
use std::cell::RefCell;
fn main() { let c = RefCell::new(vec![1, 2, 3]); let r: &mut Vec<i32>; r = &mut c.borrow_mut(); r.push(4); println!("{}", r.len()); }
