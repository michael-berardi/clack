// CL4005
use std::cell::RefCell; struct K<'a> { v: RefCell<Vec<&'a String>> } impl<'a> K<'a> { fn add(&self, s: &'a String) { self.v.borrow_mut().push(s); } } fn main() { let k = K { v: RefCell::new(vec![]) }; for i in 0..3 { let s = format!("{i}"); k.add(&s); } println!("{:?}", k.v.borrow()); }
