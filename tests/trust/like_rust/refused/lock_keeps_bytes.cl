// CL4005
use std::cell::RefCell;
fn main() {
    let kept: RefCell<Vec<&[u8]>> = RefCell::new(Vec::new());
    { let s = String::from("abc"); kept.borrow_mut().push(s.as_bytes()); }
    println!("{}", kept.borrow()[0][0]);
}
