// CL3003
use std::cell::RefCell;
thread_local! { static N: RefCell<String> = RefCell::new(String::new()); }
fn main() { println!("{}", N.borrow()); }
