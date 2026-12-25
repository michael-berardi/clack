// CL3003
fn main() { let c = std::cell::RefCell::new(vec![1]); std::thread::scope(|s| { s.spawn(|| c.borrow_mut().push(2)); s.spawn(|| println!("{}", c.borrow().len())); }); }
