// CL4005
use std::cell::RefCell;
thread_local! { static N: RefCell<String> = RefCell::new(String::new()); }
fn main() { let r = N.with(|n| n); println!("{}", r.borrow()); }
