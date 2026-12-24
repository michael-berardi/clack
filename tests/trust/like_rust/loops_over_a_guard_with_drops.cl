// The same with a `drop` of the program.
use std::rc::Rc; use std::cell::RefCell;
struct D(i32, Rc<RefCell<Vec<i32>>>);
impl Drop for D { fn drop(&mut self) { self.1.borrow_mut().push(-self.0); } }
fn g12() { let log = Rc::new(RefCell::new(vec![])); let c = RefCell::new(vec![D(1, log.clone()), D(2, log.clone())]);
    for d in c.borrow().iter() { d.1.borrow_mut().push(d.0); if d.0 == 1 { continue; } log.borrow_mut().push(10); }
    for d in c.borrow().iter() { if c.try_borrow_mut().is_err() { log.borrow_mut().push(77); } break; }
    c.borrow_mut().pop(); println!("{:?} {}", log.borrow(), Rc::strong_count(&log)); }
fn main() { g12(); }
