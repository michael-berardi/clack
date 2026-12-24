// CL4005
use std::cell::RefCell;
fn main() { let m = RefCell::new(vec![vec![1i64]]); let r; { let mut g = m.borrow_mut(); r = &mut g[0]; } r.push(1); println!("{:?}", m); }
