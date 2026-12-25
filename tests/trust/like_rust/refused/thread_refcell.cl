// CL3003
use std::cell::RefCell; use std::sync::Arc; fn main() { let r = Arc::new(RefCell::new(1)); let q = r.clone(); std::thread::spawn(move || { *q.borrow_mut() += 1; }).join().unwrap(); println!("{:?}", r); }
