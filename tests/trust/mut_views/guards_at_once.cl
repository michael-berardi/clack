use std::cell::RefCell;
fn main() { let c = RefCell::new(vec![1, 2, 3]); c.borrow_mut()[1..].fill(4); println!("{:?} {:?}", c.borrow(), &c.borrow()[1..]); c.borrow_mut()[1..][0] = 5; for x in c.borrow_mut()[1..].iter_mut() { *x += 1; } for x in &mut c.borrow_mut()[..1] { *x += 1; } println!("{:?}", c.borrow()); }
