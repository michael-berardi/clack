use std::cell::RefCell; fn main() { let c = RefCell::new(vec![1]); let x = &c.borrow().clone(); let y = &mut *c.borrow_mut(); y.push(2); println!("{:?} {:?}", x, y); }
