// CL4004
use std::cell::RefCell; struct K<'a> { v: RefCell<Vec<&'a String>> } impl<'a> K<'a> { fn add(&self, s: &'a String) { self.v.borrow_mut().push(s); } } fn main() { let mut s = String::from("a"); let k = K { v: RefCell::new(vec![]) }; k.add(&s); s.push('b'); println!("{:?}", k.v.borrow()); }
