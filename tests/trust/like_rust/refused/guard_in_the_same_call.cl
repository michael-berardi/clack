// CL4004
use std::cell::RefCell; fn f(n: usize, c: RefCell<Vec<i32>>) -> usize { n + c.into_inner().len() } fn main() { let c = RefCell::new(vec![1]); println!("{}", f(c.borrow().len(), c)); }
